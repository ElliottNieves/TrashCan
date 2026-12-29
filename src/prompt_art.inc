// A prompt tag contains a PS3 action (+1) and the bound glyph key.
// Refresh only these exact textures when a binding or layout changes.
extern unsigned tp_prompt_key(unsigned action,unsigned region);
static u32 tp_prompt_region;
static u32 tp_prompt_side(void){
    rsx_dsp_viewport vp;
    rsx_dsp_get_viewport(&g.rsx,&vp);
    if(vp.w==480 && vp.h==540 && (vp.x==0 || vp.x==480))return vp.x?2:1;
    const u32 clip=rsx_dsp_reg(&g.rsx,M_SCISSOR_HORIZONTAL);
    if(clip==(480u<<16) || clip==((480u<<16)|480))return (clip&65535)?2:1;
    return 0;
}
static int tp_prompt_size(const rsx_dsp_texture *t){
    return tp_art.prompts[0] && (((t->width==64 || t->width==256) && t->height==64) ||
        (t->width==1024 && t->height==256)) && t->dimension==2 &&
        !t->cubemap && (t->format&TEX_FMT_BASE_MASK)>=TEX_FMT_DXT1 &&
        (t->format&TEX_FMT_BASE_MASK)<=TEX_FMT_DXT45;
}
// Direction strips combine two or four bindings into one small graphic.
static u32 tp_prompt_value(u32 action){
    if(action<16)return tp_prompt_key(action,tp_prompt_region);
    u32 value=0;
    for(int i=0;i<4;++i)if(action&(i<2?1:2)){
        u32 k=tp_prompt_key(i+8,tp_prompt_region);
        if(k && k!=1+16+8+i && k!=1+32+8+i)value=(value*257u+k+i*173u)&0xffffff;
    }
    return value;
}
static int tp_prompt_changed(u32 tag){
    return tag && tp_prompt_value((tag>>24)-1)!=(tag&0xffffff);
}
static u32 tp_prompt_tag(const char *key){
    static const char *const ids[]={
        "65355344c3c1d7e4645aa77c5f811cf96c52669cf1955e619ba42b803f715ef8",
        "c9b6bad939ffabc0125bb98bc7b878f933254a7c5caeac194e2afed8e53a09b8",
        "98753adb95c4e008d8a4d07705c01edce343ccac61c52a9971909890326dbad3",
        "41812b339a7b4aa450d9137d7f053b153aaaa35698b504c8218cd99a93f058b4",
        "accf1a4d158993a13bf79e7bfa07812baec4ad335641cf4389c1f4ab9b39b5b1",
        "b10a79344853a140ab414dd836aaabda55f375d8352884c5d3c56180acd721f6"
    };
    for(u32 i=0;i<6;++i)if(!strcmp(ids[i],key)){
        u32 action=i<4?i:14;
        return ((action+1)<<24)|tp_prompt_value(action);
    }
    static const char *const strips[]={
        "b9e6497d975ffc680da270266dc6386f1a64a3335f6335a2bf0b759bd601021f",
        "3e41c6cc1954902669282896881816a8ff1b4379c98f7c04b0de4a5988609177",
        "8c71a948b3074e2f2c328e2c669596b1da21923a6da4a5561d55593df4b178fb",
        "fa5e94fd6e4a29e8abab8b27ebab17df746413d7b75308d44b31501926b73c7d",
        "cffe2c85277665846d1e93a88c00b85924f5a0342077ad7ce36b738fc54c6fb7"};
    for(u32 i=0;i<5;++i)if(!strcmp(strips[i],key)){
        u32 action=17+i/2;
        return ((action+1)<<24)|tp_prompt_value(action);
    }
    return 0;
}
// Preserve the installed title's PUSH and legal lines, including their
// alpha. Never stamp into the shared cache or the guest's source image.
static int tp_prompt_base(tp_art_item *item,u8 *target,u32 w,u32 h){
    if(!tp_art.pack[0])return 0;
    const u32 bytes=w*h*4;
    const u8 *ptr=item->base?item->base:item->pixels;
    if(ptr && item->w==w && item->h==h){memcpy(target,ptr,bytes);return 1;}
    wchar_t path[MAX_PATH];
    tp_art_path(path,tp_art.pack,item->id);
    FILE *f=_wfopen(path,L"rb");
    if(!f)return 0;
    tp_art_header hdr;
    int ok=fread(&hdr,1,16,f)==16 && !memcmp(hdr.magic,"TPRGBA1",8) &&
        hdr.w==w && hdr.h==h && fread(target,1,bytes,f)==bytes;
    fclose(f);return ok;
}
static ID3D12Resource *tp_prompt_upload(u32 key,tp_art_item *item,const rsx_dsp_texture *t,
                                        const u8 *src,u32 block,u32 fmt,u32 remap,u32 mips){
    enum { IconBytes=256*256*4, PatchW=448*4, PatchH=40*4, PatchBytes=PatchW*PatchH*4 };
    int title=t->width==1024;
    if(!block || !key || key>171)return NULL;
    wchar_t file[MAX_PATH];
    if(swprintf_s(file,MAX_PATH,L"%ls\\%u.glyph",tp_art.prompts,key)<0)return NULL;
    FILE *f=_wfopen(file,L"rb");
    if(!f)return NULL;
    char head[8];
    u32 want=title?PatchBytes:IconBytes;
    u8 *patch=(u8*)malloc(want);
    int ok=patch && fread(head,1,8,f)==8 && !memcmp(head,"TPGLYPH1",8) &&
        (!title || !fseek(f,IconBytes,SEEK_CUR)) && fread(patch,1,want,f)==want;
    fclose(f);
    if(!ok){free(patch);return NULL;}
    u32 scale=title && !tp_art.pack[0]?1:4;
    tex_level_t levels[14];u32 count=0;u64 end=0;
    u32 bytes=tp_art_levels(levels,t->width*scale,t->height*scale,mips,scale,&count,&end);
    u8 *data=end<=UPLOAD_SIZE?(u8*)malloc(bytes):NULL;
    if(!data){free(patch);return NULL;}
    if(!title)memcpy(data,patch,IconBytes);
    else if(scale==4){
        if(!tp_prompt_base(item,data,4096,1024)){free(patch);free(data);return NULL;}
        for(u32 y=0;y<PatchH;y++)
            memcpy(data+((y+96)*4096+1152)*4,patch+y*PatchW*4,PatchW*4);
    }else{
        // Original profile retains its BC level-zero resolution.
        for(u32 y=0;y<256;y+=4)for(u32 x=0;x<1024;x+=4)
            tp_art_bc(src+((y/4)*256+x/4)*block,fmt,remap,data+(y*1024+x)*4,4096);
        u8 *half=(u8*)malloc(PatchBytes/4);
        if(!half){free(patch);free(data);return NULL;}
        tex_level_t big={PatchW,PatchH,patch,PatchW*4,PatchH};
        tex_level_t mid={PatchW/2,PatchH/2,half,PatchW*2,PatchH/2};
        tp_art_reduce(&big,half,PatchW/2,PatchH/2);
        tp_art_reduce(&mid,patch,448,40);free(half);
        for(u32 y=0;y<40;y++)memcpy(data+((y+24)*1024+288)*4,patch+y*448*4,448*4);
    }
    free(patch);
    u8 *next=data;
    for(u32 i=0;i<count;i++){
        if(i)tp_art_reduce(levels+i-1,next,levels[i].w,levels[i].h);
        levels[i].data=next;next+=levels[i].row_bytes*levels[i].h;
    }
    ID3D12Resource *result=create_texture_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,levels,count);
    free(data);
    return result;
}
// Replace just the 31-texel directional symbol. Keep the adjacent label
// from the selected art pack or unpack the original BC level verbatim.
static ID3D12Resource *tp_prompt_strip(u32 action,tp_art_item *item,const rsx_dsp_texture *t,
                                      const u8 *src,u32 block,u32 fmt,u32 remap,u32 mips){
    if(!block || t->width!=256 || t->height!=64)return NULL;
    tex_level_t levels[14];u32 count=0;u64 end=0;
    u32 bytes=tp_art_levels(levels,1024,256,mips,4,&count,&end);
    u8 *data=end<=UPLOAD_SIZE?(u8*)malloc(bytes):NULL;
    if(!data)return NULL;
    if(!tp_prompt_base(item,data,1024,256)){
        u8 tile[64];
        for(u32 y=0;y<64;y+=4)for(u32 x=0;x<256;x+=4){
            tp_art_bc(src+(y/4*64+x/4)*block,fmt,remap,tile,16);
            for(u32 j=0;j<16;++j)for(u32 i=0;i<16;++i)
                memcpy(data+((y*4+j)*1024+4*x+i)*4,tile+(j/4*4+i/4)*4,4);
        }
    }
    for(int y=0;y<256;++y)memset(data+y*4096,0,124*4);
    u8 *patch=(u8*)malloc(256*256*4);
    if(!patch){free(data);return NULL;}
    for(int i=0;i<4;i++)if(action&(i<2?1:2)){
        u32 k=tp_prompt_key(i+8,tp_prompt_region);
        if(!k)k=9+i;
        wchar_t path[MAX_PATH];
        int n=swprintf_s(path,MAX_PATH,L"%ls\\%u.glyph",tp_art.prompts,k);
        FILE *f=n>0?_wfopen(path,L"rb"):NULL;char head[8];
        int ok=f && fread(head,1,8,f)==8 && !memcmp(head,"TPGLYPH1",8) && fread(patch,1,256*256*4,f)==256*256*4;
        if(f)fclose(f);
        if(!ok){free(data);free(patch);return NULL;}
        int x=i<2?62:i==2?31:93;
        int y=i>=2?128:128+(i==0?-1:1)*(action==19?55:30);
        for(int j=-27;j<27;j++)for(int a=-30;a<30;a++){
            const u8 *p=patch+((128+4*j)*256+128+4*a)*4;
            if(p[3])memcpy(data+((y+j)*1024+x+a)*4,p,4);
        }
    }
    free(patch);
    u8 *next=data;
    for(u32 i=0;i<count;i++){
        if(i)tp_art_reduce(levels+i-1,next,levels[i].w,levels[i].h);
        levels[i].data=next;next+=levels[i].row_bytes*levels[i].h;
    }
    ID3D12Resource *out=create_texture_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,levels,count);
    free(data);return out;
}
