target_link_libraries(${PORT_TARGET} PRIVATE bcrypt)
tp_edit("static ID3D12PipelineState* build_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/unused_srv.inc\"\nstatic ID3D12PipelineState* build_pso(")
tp_edit("    const u32 ps_length = (u32)strlen(ps_hlsl);"
        "    const u32 ps_length = (u32)strlen(ps_hlsl);\n    tp_unused_build(g.n_psos,ps_hlsl,ps_length);")
tp_edit("    tp_bind_begin(tp_draw_reference);" "    tp_unused_begin();\n    tp_bind_begin(tp_draw_reference);")
# The existing constant-upload hook tracks the active slot on hit and miss.
tp_edit("    const int tp_focus_mix = tp_is_focus_mix(&sf, n_tri);" [=[
    const int tp_focus_mix = tp_is_focus_mix(&sf, n_tri);
    const unsigned tp_remove = tp_unused.enabled && tp_cb.slot < g.n_psos &&
        g.psos[tp_cb.slot].pso == pso ? tp_unused.removable[tp_cb.slot] : 0;
]=])
tp_edit("            slots[u] = SRV_SURFACE_BASE + sampled;" [=[
            if (tp_remove && !t.location && t.remap == 0xaae4 &&
                tp_unused_alias(tp_remove, u, t.offset, t.format, t.width, t.height) &&
                g.surfaces[sampled].w == t.width && g.surfaces[sampled].h == t.height &&
                slots[u] == SRV_WHITE) {
                if (u == 1) ++tp_unused.t1; else ++tp_unused.t3;
                continue;
            }
            slots[u] = SRV_SURFACE_BASE + sampled;]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_unused.enabled && (tp_pose_log || tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-unused-srv] frame=%u matched=%llu t1=%llu t3=%llu\n",
                g_ld_frames,tp_unused.matched,tp_unused.t1,tp_unused.t3);
    ld_flush(LD_FLUSH_PRESENT);]=])
