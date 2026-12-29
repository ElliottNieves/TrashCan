# Keep pose packets behind the same safety boundary as deferred colour returns.
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/colour_hold.inc\""
        "static void tp_emit_poses(void);\n#define TP_BEFORE_COLOUR_RETURN() tp_emit_poses()\n#include \"${CMAKE_CURRENT_LIST_DIR}/colour_hold.inc\"")
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/bind_reuse.inc\""
        "#include \"${CMAKE_CURRENT_LIST_DIR}/bind_reuse.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/pose_batch.inc\"")
tp_edit("    tp_bind_begin(tp_draw_reference);" [=[    tp_bind_begin(tp_draw_reference);
    memset(&tp_pose_batch,0,sizeof(tp_pose_batch));
    tp_pose_batch.enabled=tp_colour_hold.enabled && tp_bind.enabled && !getenv("TP_LEGACY_POSE_BATCH");
]=])
tp_edit("    D3D12_CPU_DESCRIPTOR_HANDLE dsv; int have_dsv = 0;" [=[    D3D12_CPU_DESCRIPTOR_HANDLE dsv; int have_dsv = 0;
    int tp_queue_this;]=])
tp_edit([=[        g.list->lpVtbl->OMSetRenderTargets(g.list, n_mrt, rtvs, FALSE,
                                           have_dsv ? &dsv : NULL);]=]
        [=[        tp_queue_this=tp_primary_targets(n_mrt,rtvs,have_dsv ? &dsv : NULL,
            tp_pose_on && tp_colour_hold.armed && !vtex_mask && vertex_stride &&
            (!indexed || draw_ib_bytes>0));]=])
tp_edit("    if (indexed) {\n        D3D12_INDEX_BUFFER_VIEW ibv;"
        "    D3D12_INDEX_BUFFER_VIEW ibv={0};\n    if (indexed) {")
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    ld_flush(LD_FLUSH_PRESENT);
    if(tp_pose_batch.enabled && (tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-pose-run] frame=%u queued=%llu dispatched=%llu runs=%llu\n",
            g_ld_frames,tp_pose_batch.queued,tp_pose_batch.dispatched,tp_pose_batch.runs);]=])
