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
static NativeGlyph *native_glyph(uint32_t ch,const MAT2 &matrix) {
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
    const DWORD n=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&g,0,nullptr,&matrix);
    if(n==GDI_ERROR || n>65536)return nullptr;
    oldest->key=key;
    oldest->metric=g;
    oldest->length=n;
    oldest->mask.clear();
    oldest->age=++age;
    return oldest;
}
