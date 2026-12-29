# The 26 constants and alpha slot already reserve a 512-byte CBV.
tp_edit("    g.ps_cb_used += allocation_bytes;" [=[    if(hk_line_draw)hk_line_upload(destination,value_slots,allocation_bytes);
    g.ps_cb_used += allocation_bytes;]=])
# Include immediately after hk_drops.cmake. Diagnostic options inherit
# all guards and fallback behaviour from the primary mask variant.
tp_edit("static ID3D12PipelineState* get_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/hk_drops_edge.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("    hk_drops_init();" "    hk_drops_init();\n    hk_edge_init();")
tp_edit("    const u32 tp_pass = tp_focus_pass(tp_count);" [=[
    const int hk_edge=hk_edge_pass(tp_count,fp_ctrl,&rs);
    if(hk_edge){
        const u32 tag=0x44524500u | tp_scale;
        if(hk_line_enabled){
            const u32 profile=0x57415645u;
            key=fnv1a(&profile,sizeof(profile),key);
        }
        key=fnv1a(&tag,sizeof(tag),key);
    }
    const u32 tp_pass = tp_focus_pass(tp_count);]=])
tp_edit("            if(match)pso=build_pso(vs_hlsl,hk_drops_text,&rs,masked_layout,packed_payload);" [=[
            if(match && hk_corner_ok){
                pso=build_pso(vs_hlsl,hk_corner_text,&rs,masked_layout,packed_payload);
                if(!(hk_edge_logged&1)){
                    hk_edge_logged|=1;
                    fprintf(stderr,"[tp-drops-edge] corners matched=%d frame=%u\n",pso!=NULL,g_ld_frames);
                }
            }
            if(match && !pso)pso=build_pso(vs_hlsl,hk_drops_text,&rs,masked_layout,packed_payload);
            hk_edge_filter_ok=pso!=NULL;]=])
tp_edit([=[        if(!pso)pso=build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);]=] [=[
        if(!pso && hk_edge){
            if(!strcmp(ps_hlsl,hk_edge_origin))
                pso=build_pso(vs_hlsl,hk_edge_text,&rs,masked_layout,packed_payload);
            if(!(hk_edge_logged&2)){
                hk_edge_logged|=2;
                fprintf(stderr,"[tp-drops-edge] coverage matched=%d frame=%u\n",pso!=NULL,g_ld_frames);
            }
        }
        if(!pso)pso=build_pso(
            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);]=])
