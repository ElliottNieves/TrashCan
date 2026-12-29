# Include after pso_warm.cmake and before emitting tp_video.c.
# Both calls are guarded independently. The shader key, actual branch bits,
# fetch plan generation, transform data and command order are unchanged.
tp_edit("static int ld_current_vertex_layout(rsx_vertex_layout_plan* layout)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/hk_draw_vp.h\"\nstatic int ld_current_vertex_layout(rsx_vertex_layout_plan* layout)")
tp_edit([=[    const u32 vp_instrs = rsx_vp_program_size_instrs(
        vp_uc, (RSX_DSP_VP_INSTR - start) * 16);
    rsx_vp_input_analysis analysis = {0xFFFFu, 0};]=]
[=[    if(hk_draw_vp.enabled && !tp_draw_reference){
        const hk_draw_plan usage=hk_draw_program(vp_uc,(RSX_DSP_VP_INSTR-start)*16u,tp_draw_check);
        ld_layout_plan_get(usage.inputs,layout);
        return usage.instructions!=0;
    }
    const u32 vp_instrs = rsx_vp_program_size_instrs(
        vp_uc, (RSX_DSP_VP_INSTR - start) * 16);
    rsx_vp_input_analysis analysis = {0xFFFFu, 0};]=])
tp_edit("    const u32 vp_instrs = rsx_vp_program_size_instrs(vp_uc, (RSX_DSP_VP_INSTR - start) * 16);" [=[
    const int hk_use_vp=hk_draw_vp.enabled && !tp_draw_reference;
    hk_draw_plan hk_usage={0};
    if(hk_use_vp)hk_usage=hk_draw_program(vp_uc,(RSX_DSP_VP_INSTR-start)*16u,tp_draw_check);
    const u32 vp_instrs = hk_use_vp ? hk_usage.instructions :
        rsx_vp_program_size_instrs(vp_uc, (RSX_DSP_VP_INSTR - start) * 16);]=])
tp_edit("    const u32 txl_mask = vp_txl_unit_mask(vp_uc, vp_instrs);"
        "    const u32 txl_mask = hk_use_vp ? hk_usage.txl : vp_txl_unit_mask(vp_uc, vp_instrs);")
tp_edit("    const int vp_branch_bits_used = rsx_vp_uses_branch_bits(vp_uc, vp_instrs * 16);"
        "    const int vp_branch_bits_used = hk_use_vp ? hk_usage.uses_branch_bits : rsx_vp_uses_branch_bits(vp_uc, vp_instrs * 16);")
tp_edit([=[    tp_draw_check=getenv("TP_DRAW_CHECK")!=NULL;]=] [=[
    tp_draw_check=getenv("TP_DRAW_CHECK")!=NULL;
    memset(&hk_draw_vp,0,sizeof(hk_draw_vp));
    { const char *s=getenv("TP_HK_DRAW_VP");
      hk_draw_vp.enabled=!tp_draw_reference && s && !strcmp(s,"1"); }]=])
tp_edit("    if((tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)" [=[
    if(hk_draw_vp.enabled && (tp_draw_check || tp_gpu.enabled || tp_pose_log) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-vp-input] frame=%u hits=%llu misses=%llu checked=%llu\n",
                g_ld_frames,hk_draw_vp.hits,hk_draw_vp.misses,hk_draw_vp.checked);
    if((tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)]=])
