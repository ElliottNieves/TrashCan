tp_edit("static ID3D12PipelineState* get_pso(" "#include \"${CMAKE_CURRENT_LIST_DIR}/constant_upload.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("            return g.psos[i].pso;" "            tp_cb.slot=i;\n            return g.psos[i].pso;")
tp_edit("    g.psos[g.n_psos].key = key;" "    tp_cb_build(g.n_psos,vp_uc,vp_instrs,vi>0?vs_hlsl:NULL);\n    g.psos[g.n_psos].key = key;")
tp_edit("    memcpy(cbdst, g.rsx.constants, RSX_DSP_NUM_CONSTANTS * 16);\n    memcpy(cbdst + 512 * 16, xf, sizeof(xf));" "#include \"${CMAKE_CURRENT_LIST_DIR}/aspect.inc\"\n    tp_cb_upload(cbdst,pso,xf,NULL);")
tp_edit("    tp_gpu_start();" "    tp_cb_begin();\n    tp_gpu_start();")
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_cb.enabled && (tp_pose_log || tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-cb] frame=%u copies=%llu sparse=%llu bytes=%llu verified=%llu\n",
                g_ld_frames,tp_cb.copies,tp_cb.sparse,tp_cb.bytes,tp_cb.verified);
    ld_flush(LD_FLUSH_PRESENT);]=])
