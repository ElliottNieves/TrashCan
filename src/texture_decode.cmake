# Let the normal resource allocation, ring accounting, copy and transition
# handle the upload. Only replace how a checked one-level surface is filled.
tp_edit("static ID3D12Resource* create_texture_mipped(DXGI_FORMAT fmt, const tex_level_t* lv, u32 n)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_linear.h\"\nstatic ID3D12Resource* tp_record_mipped(DXGI_FORMAT fmt, const tex_level_t* lv, u32 n, u32 source_pitch, u32 remap)")
tp_edit("        if ((u64)start + (u64)pitch * lv[m].rows > UPLOAD_SIZE) break;"
        "        /* tp_upload_mipped checked the complete chain before recording. */")
tp_edit("        if (pitch == lv[m].row_bytes)"
[=[        if (source_pitch)
            tp_linear_upload(g.upload_mapped+start,pitch,lv[m].data,source_pitch,lv[m].w,lv[m].h,remap);
        else if (pitch == lv[m].row_bytes)]=])
tp_edit("static ID3D12Resource* create_texture_cube("
[=[static ID3D12Resource *tp_extra_upload(DXGI_FORMAT,const tex_level_t*,u32,u32,u32,u64);
static ID3D12Resource *tp_upload_mipped(DXGI_FORMAT fmt,const tex_level_t *lv,u32 n,u32 source_pitch,u32 remap){
    const u64 bytes=tp_upload_bytes(lv,n);
    const u64 start=((u64)g.upload_used+511u)&~511ull;
    if(!bytes || bytes>UPLOAD_SIZE)return NULL;
    if(start+bytes>UPLOAD_SIZE)return tp_extra_upload(fmt,lv,n,source_pitch,remap,bytes);
    return tp_record_mipped(fmt,lv,n,source_pitch,remap);
}
static ID3D12Resource* create_texture_mipped(DXGI_FORMAT fmt,const tex_level_t* lv,u32 n){
    return tp_upload_mipped(fmt,lv,n,0,0);
}
static ID3D12Resource* create_texture_cube(]=])
tp_edit("    u8* rgba[14] = {0};"
[=[    if(snapshot && linear && base_fmt==TEX_FMT_A8R8G8B8 && !t->cubemap && n_mips==1){
        const u32 pitch=t->pitch?t->pitch:w*4;
        if(tp_direct_linear(w,h,pitch,span,remap) && !getenv("LD_TEXRGBA_DUMP")){
            const tex_level_t level={w,h,src,w*4,h};
            return tp_upload_mipped(DXGI_FORMAT_R8G8B8A8_UNORM,&level,1,pitch,remap);
        }
    }
    u8* rgba[14] = {0};]=])

tp_edit("static ID3D12Resource* decode_guest_texture("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_decode.inc\"\nstatic ID3D12Resource* decode_guest_texture(")
tp_edit([=[        for (u32 y = 0; y < mh; y++)
            for (u32 x = 0; x < mw; x++) {
                const u8* pixel = linear
                    ? level_src + (size_t)y * pitch + (size_t)x * texel_size
                    : level_src + (size_t)morton_index(x, y, lw, lh) * texel_size;
                decode_texel(base_fmt, pixel, remap,
                             rgba[n] + ((size_t)y * mw + x) * 4);
            }]=]
        "        tp_decode_level(rgba[n],level_src,mw,mh,lw,lh,pitch,texel_size,linear,base_fmt,remap);")
tp_edit([=[                for (u32 y = 0; y < mh; y++)
                    for (u32 x = 0; x < mw; x++) {
                        const u8* pixel = linear
                            ? level_src + (size_t)y * pitch +
                                (size_t)x * texel_size
                            : level_src +
                                (size_t)morton_index(x, y, lw, lh) *
                                    texel_size;
                        decode_texel(
                            base_fmt, pixel, remap,
                            rgba[level] + ((size_t)y * mw + x) * 4);
                    }]=]
        "                tp_decode_level(rgba[level],level_src,mw,mh,lw,lh,pitch,texel_size,linear,base_fmt,remap);")

# Miss timing is opt-in. Split snapshot and lookup costs from upload or
# fallback decode without doing extra work on texture hits.
tp_edit("        replacement.content_hash = tp_texture_hash(index,t,&readable,&initial_src);"
[=[        LARGE_INTEGER a,b,c,d;
        if(tp_art.timing)QueryPerformanceCounter(&a);
        replacement.content_hash = tp_texture_hash(index,t,&readable,&initial_src);
        if(tp_art.timing)QueryPerformanceCounter(&b);]=])
tp_edit("        if (replacement.tex)\n            replacement.tp_art_rgba = 1;"
        "        if(tp_art.timing)QueryPerformanceCounter(&c);\n        if (replacement.tex)\n            replacement.tp_art_rgba = 1;")
tp_edit("            replacement.tex = decode_guest_texture_profiled(t, remap, initial_src);"
[=[            replacement.tex = decode_guest_texture_profiled(t, remap, initial_src);
        if(tp_art.timing) {
            LARGE_INTEGER freq;
            QueryPerformanceCounter(&d);
            QueryPerformanceFrequency(&freq);
            const double ms=1000.0/freq.QuadPart;
            if((d.QuadPart-a.QuadPart)*ms>=0.10)
                fprintf(stderr,"[tp-tex-miss] frame=%u index=%u fmt=%02x remap=%04x size=%ux%u custom=%u snapshot=%.3f lookup=%.3f decode=%.3f\n",
                    g_ld_frames,index,t->format&255,remap,t->width,t->height,replacement.tp_art_rgba,
                    (b.QuadPart-a.QuadPart)*ms,(c.QuadPart-b.QuadPart)*ms,(d.QuadPart-c.QuadPart)*ms);
        }]=])
