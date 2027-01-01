# Use the exact upstream hash loop on both slow paths. Leave the independent
# second read for the upstream texture race diagnostic untouched.
string(FIND "${src}" "    /* One hash per cached texture per presented frame." t_begin)
string(FIND "${src}" "    *readable = 1;\n    return hash;" t_end)
if(t_begin LESS 0 OR t_end LESS t_begin)
    message(FATAL_ERROR "Review texture hashing in live draw")
endif()
math(EXPR t_len "${t_end} - ${t_begin}")
string(SUBSTRING "${src}" ${t_begin} ${t_len} t_loop)
tp_edit("${t_loop}" "    u64 hash=tp_source_hash(src,span);\n")
tp_edit("static u64 texture_content_hash(" "static u64 tp_source_hash(const u8* src,u32 span){\n${t_loop}    return hash;\n}\nstatic u64 texture_content_hash(")
tp_edit("static ID3D12Resource* decode_guest_texture(" "#include \"${CMAKE_CURRENT_LIST_DIR}/texture.inc\"\nstatic ID3D12Resource* decode_guest_texture(")
tp_edit("const u64 hash = texture_content_hash(t, &readable);" "const u8* upload_src=NULL;\n            const u64 hash = tp_texture_hash(i,t,&readable,&upload_src);")
# The decode consumes the exact validated bytes. If no snapshot is available
# the source remains the mapped guest pointer, as in the original renderer.
tp_edit("decode_guest_texture(const rsx_dsp_texture* t, u32 remap)" "decode_guest_texture(const rsx_dsp_texture* t, u32 remap, const u8 *snapshot)")
tp_edit("decode_guest_texture_profiled(\n    const rsx_dsp_texture* texture, u32 remap)" "decode_guest_texture_profiled(\n    const rsx_dsp_texture* texture, u32 remap, const u8 *snapshot)")
tp_edit("decode_guest_texture(texture, remap);" "decode_guest_texture(texture, remap, snapshot);")
foreach(bytes IN ITEMS total span)
    tp_edit("const u8* src = guest_ptr(t->location, t->offset, ${bytes});" "const u8* src = snapshot ? snapshot : guest_ptr(t->location, t->offset, ${bytes});")
endforeach()
tp_edit("                    decode_guest_texture_profiled(t, remap);" "                    decode_guest_texture_profiled(t, remap, upload_src);")
tp_edit([=[        replacement.content_hash = texture_content_hash(t, &readable);
    }
    replacement.tex = decode_guest_texture_profiled(t, remap);]=]
[=[        const u8* initial_src=NULL;
        replacement.content_hash = tp_texture_hash(index,t,&readable,&initial_src);
        replacement.tex = decode_guest_texture_profiled(t, remap, initial_src);
    }]=])
tp_edit("    tp_gpu_start();" [=[
    tp_snapshots=getenv("TP_TEXTURE_COMPARE")!=NULL && !tp_draw_reference && !getenv("LD_TEX_RACE") && !getenv("LD_TEXSRC_DBG");
    tp_verify_textures=tp_draw_check;
    tp_watch_enabled=tp_snapshots && tp_guest_write_watch;
    if(tp_watch_enabled)fprintf(stderr,"[tp-texture-watch] enabled\n");
    tp_gpu_start();
]=])
tp_edit("    tp_gpu_drop();" "    tp_release_textures();\n    tp_gpu_drop();")
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[
    if(tp_snapshots && (tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-texture] frame=%u hits=%llu misses=%llu checked=%llu bytes=%llu reserved=%zu\n",
            g_ld_frames,tp_hits,tp_misses,tp_proved,tp_bytes,tp_reserved);
    if(tp_snapshots && (tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0 &&
       (tp_reclaims || tp_uncached))
        fprintf(stderr,"[tp-texture-budget] frame=%u reclaimed=%llu reused=%llu fallback=%llu\n",
                g_ld_frames,tp_reclaims,tp_recycles,tp_uncached);
    if(tp_watch_enabled && (tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-texture-watch] frame=%u clean=%llu skipped_bytes=%llu dirty=%llu\n",
            g_ld_frames,tp_watch_hits,tp_watch_bytes,tp_watch_dirty);
    ld_flush(LD_FLUSH_PRESENT);
]=])
