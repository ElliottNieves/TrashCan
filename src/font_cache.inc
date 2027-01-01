/* GDI can rasterize even for a size query. Retain the original metrics
 * and, on the first draw, an unclipped mask. Never cache guest pointers,
 * destination padding, positioning, or the result of clipping. */
struct GlyphKey {
    uint32_t ch;
    int size,width,index;
    bool italic,bold;
    MAT2 transform;
    bool matches(const GlyphKey &k) const {
        return ch==k.ch && size==k.size && width==k.width && index==k.index &&
            italic==k.italic && bold==k.bold &&
            !std::memcmp(&transform,&k.transform,sizeof transform);
    }
    uint32_t group() const {
        return (ch*0x9e3779b1u+size*641u+width*127u+index*17u)>>26;
    }
};
static GlyphKey glyph_key(uint32_t ch,const MAT2 &m) {
    return {ch,face.size,face.width,face.current,face.italic,face.bold,m};
}
// Windows can return metrics and a mask together. The maximum size is
// already bounded by the guest slot or the 4x display tile. Use a temporary
// buffer so a failed draw cannot overwrite an existing cache entry. GDI
// may leave row padding untouched, so clear the used range after each copy.
static DWORD draw_mask(uint32_t ch,const MAT2 &m,GLYPHMETRICS &metric,
                       std::vector<uint8_t> &mask,DWORD limit){
    static thread_local std::vector<uint8_t> scratch;
    if(scratch.size()<limit)scratch.resize(limit);
    // A space can have advance and bearings but no bitmap. On some
    // installed fonts requesting pixels for it returns GDI_ERROR.
    DWORD n=ch==32?GDI_ERROR:GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metric,limit,scratch.data(),&m);
    if(!n || n==GDI_ERROR || n>limit){
        if(ch!=32)std::memset(scratch.data(),0,limit);
        metric={};
        n=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metric,0,nullptr,&m);
        if(n==GDI_ERROR || n>limit)return GDI_ERROR;
        if(n && GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metric,n,scratch.data(),&m)!=n){
            std::memset(scratch.data(),0,n);
            return GDI_ERROR;
        }
    }
    mask.resize(n);
    for(DWORD i=0;i<n;i++)mask[i]=uint8_t((scratch[i]*255+32)/64);
    std::memset(scratch.data(),0,n);
    return n;
}
struct NativeGlyph {
    GlyphKey key{};
    GLYPHMETRICS metric{};
    DWORD length=0;
    uint64_t age=0;
    std::vector<uint8_t> mask;
    bool copy(uint8_t *dest) {
        if(!length)return true;
        if(mask.empty()){
            GLYPHMETRICS m{};
            mask.resize(length);
            if(GetGlyphOutlineW(face.dc,key.ch,GGO_GRAY8_BITMAP,&m,length,
                                mask.data(),&key.transform)!=length){
                mask.clear();
                return false;
            }
            for(auto &v:mask)v=uint8_t((v*255+32)/64);
        }
        std::memcpy(dest,mask.data(),length);
        return true;
    }
};
static NativeGlyph *native_glyph(uint32_t ch,const MAT2 &matrix,bool drawing=false) {
    /* Per-thread like the DC. Limit to 256 glyphs across all faces. */
    static thread_local NativeGlyph groups[64][4];
    static thread_local uint64_t age;
    const auto key=glyph_key(ch,matrix);
    auto &set=groups[key.group()];
    auto *oldest=&set[0];
    for(auto &entry:set){
        if(entry.age && entry.key.matches(key)){
            entry.age=++age;
            return &entry;
        }
        if(entry.age<oldest->age)oldest=&entry;
    }
    GLYPHMETRICS g{};
    DWORD n=drawing?draw_mask(ch,matrix,g,oldest->mask,65536):GDI_ERROR;
    if(n==GDI_ERROR){
        // A metrics request must still succeed if rasterisation failed.
        g={};
        n=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&g,0,nullptr,&matrix);
        if(n!=GDI_ERROR && n<=65536)oldest->mask.clear();
    }
    if(n==GDI_ERROR || n>65536)return nullptr;
    oldest->key=key;
    oldest->metric=g;
    oldest->length=n;
    oldest->age=++age;
    return oldest;
}
