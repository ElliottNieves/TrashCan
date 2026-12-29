tp_edit("static int sampler_table_needs_flush(const u32 slots[SMP_TABLE_SIZE])"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/draw_fast.inc\"\nstatic int sampler_table_needs_flush(const u32 slots[SMP_TABLE_SIZE])")
tp_edit("    tp_gpu_start();" "    tp_draw_reference=getenv(\"TP_DRAW_REFERENCE\")!=NULL;\n    tp_draw_check=getenv(\"TP_DRAW_CHECK\")!=NULL;\n    tp_gpu_start();")
tp_edit("    u64 key = fnv1a(\n        vp_uc, vp_instrs * 16, 1469598103934665603ull);"
        "    const u64 tp_vp=tp_vertex_key(vp_uc,vp_instrs*16);\n    u64 key = tp_vp;")
tp_edit("    g_ld_current_pso.vp_hash = fnv1a(\n        vp_uc, vp_instrs * 16, 1469598103934665603ull);"
        "    g_ld_current_pso.vp_hash = tp_vp;")
tp_edit([=[        for (u32 i = 0; i < dc.n_refs; i++) {
            u8* destination = layout->stride
                ? dc.compact_verts + (u64)i * layout->stride : NULL;
            if (!rsx_vertex_fetch_one(
                    &dc.fetch_plan, &dc.refs[i], destination)) {
                dc.fetch_ok = 0;
                return;
            }
        }]=] [=[        if(!tp_fetch(&dc.fetch_plan,dc.refs,dc.n_refs,dc.compact_verts)) {
            dc.fetch_ok=0;
            return;
        }]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if((tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-verify] frame=%u vp_hits=%llu vp_checked=%llu vertices_checked=%llu\n",
            g_ld_frames,tp_vp_hits,tp_key_checked,tp_vertex_checked);
    ld_flush(LD_FLUSH_PRESENT);]=])
