# Include after pso_warm.cmake, immediately before tp_video.c is written.
tp_edit("static ID3D12PipelineState* get_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/hk_shadows.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("    tp_prepare_focus();" "    tp_prepare_focus();\n    hk_shadows_init();")
tp_edit("    const u32 tp_pass = tp_focus_pass(tp_count);" [=[
    const u32 hk_axis=hk_shadow_pass(tp_count,rs.rt_count);
    if(hk_axis){
        const u32 tag=0x53480000u | (tp_scale<<8) | hk_axis;
        key=fnv1a(&tag,sizeof(tag),key);
    }
    const u32 tp_pass = tp_focus_pass(tp_count);]=])
tp_edit([=[    if (vi > 0 && fi > 0)
        pso = build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);]=] [=[
    if (vi > 0 && fi > 0) {
        if(hk_axis && hk_shadow_original(ps_hlsl)){
            pso=build_pso(vs_hlsl,hk_shadow_text[hk_axis-1],&rs,masked_layout,packed_payload);
            if(!(hk_shadow_logged&(1u<<hk_axis))){
                hk_shadow_logged|=1u<<hk_axis;
                fprintf(stderr,"[tp-shadows] %s axis=%u frame=%u\n",
                        pso?"matched":"pipeline failed, retaining original",hk_axis,g_ld_frames);
            }
        }
        if(!pso)pso=build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);
    }]=])
