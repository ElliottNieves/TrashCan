# Include after hk_shadows.cmake and before writing tp_video.c.
tp_edit("static ID3D12PipelineState* get_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/hk_drops.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("    tp_pso_start();" "    hk_drops_init();\n    tp_pso_start();")
tp_edit("    const u32 tp_pass = tp_focus_pass(tp_count);" [=[
    const int hk_drop=hk_drops_pass(tp_count,fp_ctrl,&rs);
    if(hk_drop){
        const u32 tag=0x44525000u | tp_scale;
        key=fnv1a(&tag,sizeof(tag),key);
    }
    const u32 tp_pass = tp_focus_pass(tp_count);]=])
tp_edit([=[        if(!pso)pso=build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);]=] [=[
        if(!pso && hk_drop){
            const int match=!strcmp(ps_hlsl,hk_drops_original);
            if(match)pso=build_pso(vs_hlsl,hk_drops_text,&rs,masked_layout,packed_payload);
            if(!(hk_drops_seen&256u)){
                hk_drops_seen|=256u;
                fprintf(stderr,"[tp-drops] %s frame=%u\n",
                        pso?"matched":(match?"pipeline failed, retaining original":"source mismatch"),
                        g_ld_frames);
            }
        }
        if(!pso)pso=build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);]=])
