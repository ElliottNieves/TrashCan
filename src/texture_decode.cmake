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
