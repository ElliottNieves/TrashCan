# Replace only the equality fast path. A mismatch still re-enters the
# original snapshot, hash, race check, recovery and guest upload path.
file(READ "${CMAKE_CURRENT_LIST_DIR}/texture.inc" tp_equal_src)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/texture.inc")
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/texture.inc\""
        "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_equal.h\"\nstatic int tp_texture_vector;\n${tp_equal_src}")
tp_edit("#include \"texture_watch.h\"" "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_watch.h\"")
tp_edit("clean || !memcmp(s->bytes,src,span)"
        [=[clean || (tp_texture_vector ?
            tp_texture_equal_avx2(s->bytes,src,span) : !memcmp(s->bytes,src,span))]=])
tp_edit("    tp_verify_textures=tp_draw_check;" [=[
    tp_verify_textures=tp_draw_check;
    {
        const char *s=getenv("TP_TEXTURE_AVX2");
        tp_texture_vector=tp_snapshots && s && !strcmp(s,"1") &&
#ifdef TP_CPU_DISPATCH
                          tp_fast_cpu &&
#endif
                          IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE);
        if(tp_texture_vector)fprintf(stderr,"[tp-texture] AVX2 equality enabled\n");
    }]=])
