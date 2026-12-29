# Keep the original single-vertex check and reference mode from draw_fast.
# The replacement applies solely to that helper's bulk call.
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/draw_fast.inc\""
        "#include \"${CMAKE_CURRENT_LIST_DIR}/vertex_unpack.inc\"\n#define rsx_vertex_fetch_many tp_unpack_many\n#include \"${CMAKE_CURRENT_LIST_DIR}/draw_fast.inc\"\n#undef rsx_vertex_fetch_many")
tp_edit("    tp_gpu_start();" [=[    memset(&tp_unpack,0,sizeof(tp_unpack));
    tp_unpack.enabled=!getenv("TP_LEGACY_UNPACK") && !tp_draw_reference;
    if(tp_unpack.enabled)fprintf(stderr,"[tp-unpack] SSE4.1 enabled check=%d\n",tp_draw_check);
    tp_gpu_start();]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_unpack.enabled && (tp_pose_log || tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-unpack] frame=%u fast=%llu fallback=%llu vertices=%llu\n",
                g_ld_frames,tp_unpack.fast,tp_unpack.fallback,tp_unpack.vertices);
    ld_flush(LD_FLUSH_PRESENT);]=])
