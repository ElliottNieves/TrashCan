// Keep a display-only record of system glyphs. The PPU still receives
// identical metrics, masks, row strides and clipping. Do not infer text
// from a texture's address alone. A recycled buffer must match the entire
// guest-composited ink mask before it can use a higher-resolution copy.
struct LabelRun {
    uint32_t address=0,width=0,height=0;
    int prevX=0,prevLine=0;
    uint64_t age=0;
    bool ink=false;
    std::vector<uint8_t> coverage,large;
};
static LabelRun runs[8];
static uint64_t serial;
static SRWLOCK labelLock=SRWLOCK_INIT;
struct InkTile {
    uint32_t ch=0;
    int size=0,width=0,stride=0,rows=0,ox=0,oy=0;
    bool bold=false,italic=false;
    MAT2 transform{};
    std::vector<uint8_t> bits;
};
static InkTile *larger_tile(uint32_t ch,const MAT2& m) {
    static thread_local InkTile cache[96];
    auto& q=cache[ch%96];
    if(q.size==face.size && q.width==face.width && q.bold==face.bold &&
       q.italic==face.italic && ch==q.ch && !std::memcmp(&m,&q.transform,sizeof m))return &q;
    MAT2 big=m;
    for(FIXED *v:{&big.eM11,&big.eM22}){
        int scaled=(int(v->value)*65536+v->fract)*4;
        v->value=SHORT(scaled>>16);v->fract=WORD(scaled);
    }
    GLYPHMETRICS metric{};
    DWORD size=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metric,0,nullptr,&big);
    if(!size||size>512*512)return nullptr;
    q.size=0;q.bits.resize(size);
    if(GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metric,size,q.bits.data(),&big)!=size)return nullptr;
    q.stride=(metric.gmBlackBoxX+3)&~3u;q.rows=metric.gmBlackBoxY;
    if(q.stride<=0 || q.rows<=0 || size_t(q.rows)*q.stride>size)return nullptr;
    q.ox=metric.gmptGlyphOrigin.x;q.oy=metric.gmptGlyphOrigin.y;
    q.transform=m;q.size=face.size;q.width=face.width;q.ch=ch;
    q.bold=face.bold;q.italic=face.italic;
    for(auto &a:q.bits)a=uint8_t((a*255+32)/64);
    return &q;
}
static void remember(uint32_t surface,uint32_t ch,const MAT2 &matrix,int line,
                     int x,int y,int w,int h,int sx,int sy,int bx,int by,
                     const uint8_t *native,int row){
    static const bool enabled=std::getenv("TP_DISPLAY_TEXT")!=nullptr;
    if(!enabled || !w || !h || x<0 || y<0)return;
    uint32_t dest=vm_read32(surface),W=vm_read32(surface+12),H=vm_read32(surface+16);
    if(!dest || !W || !H || W>1024 || H>512 || W*H>131072 ||
       unsigned(x+w)>W || unsigned(y+h)>H || vm_read32(surface+4)<W*4)return;
    auto *q=larger_tile(ch,matrix);
    if(!q)return;
    AcquireSRWLockExclusive(&labelLock);
    auto *run=&runs[0];
    for(auto &v:runs){
        if(v.address==dest){run=&v;break;}
        if(v.age<run->age)run=&v;
    }
    if(run->address!=dest || W!=run->width || H!=run->height ||
       line<run->prevLine || (line==run->prevLine && x<=run->prevX)){
        run->address=dest;run->width=W;run->height=H;
        run->coverage.assign(W*H,0);
        run->large.assign(W*H*16,0);
        run->ink=false;
    }
    run->prevX=x;run->prevLine=line;run->age=++serial;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        auto a=native[(sy+j)*row+sx+i];
        if(a){run->coverage[(y+j)*W+x+i]=a;run->ink=true;}
    }
    // Bearings are baseline-relative. The game may have clipped the
    // first row or column already, including on a partially visible line.
    for(int j=0;j<h*4;j++){
        int v=j+4*(sy-by)+q->oy;
        if(v<0||v>=q->rows)continue;
        for(int i=0;i<w*4;i++){
            int u=i+4*(sx+bx)-q->ox;
            if(u<0||u>=q->stride)continue;
            auto a=q->bits[v*q->stride+u];
            if(a)run->large[(4*y+j)*4*W+4*x+i]=a;
        }
    }
    ReleaseSRWLockExclusive(&labelLock);
}
extern "C" uint8_t *tp_display_mask(const uint8_t *src,unsigned w,unsigned h,unsigned pitch,int *white){
    // Only the renderer reads completed runs. Do not stall the producer
    // if the UI is composing another line at this instant.
    if(!TryAcquireSRWLockShared(&labelLock))return nullptr;
    uint8_t *copy=nullptr;
    for(auto &r:runs){
        if(!r.ink||r.width!=w||r.height!=h)continue;
        bool grey=true,plain=true;
        for(unsigned y=0;y<h && (grey||plain);y++)for(unsigned x=0;x<w;x++){
            const auto *p=src+y*pitch+4*x;
            uint8_t a=r.coverage[y*w+x];
            if(p[0]!=a || p[1]!=p[2] || p[1]!=p[3]){grey=plain=false;break;}
            grey=grey&&p[1]==a;
            plain=plain&&p[1]==255;
            if(!grey&&!plain)break;
        }
        if(!grey&&!plain)continue;
        copy=static_cast<uint8_t*>(std::malloc(r.large.size()));
        if(copy){std::memcpy(copy,r.large.data(),r.large.size());*white=plain;}
        break;
    }
    ReleaseSRWLockShared(&labelLock);
    return copy;
}
