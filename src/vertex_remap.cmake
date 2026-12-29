tp_edit("static void fetch_batches_hoisted("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/vertex_remap.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/vertex_index16.inc\"\nstatic void fetch_batches_hoisted(")
tp_edit("        const u32 restart_value = rsx_dsp_restart_index(&g.rsx);" [=[        const u32 restart_value = rsx_dsp_restart_index(&g.rsx);
        if(packed_payload && tp_index16_run(&index_array,base_index,restart_enabled,restart_value)){
            if(!dc.fetch_ok)return;
            goto tp_vertex_plan;
        }]=])
tp_edit("    dc.layout = *layout;\n    rsx_vertex_fetch_plan_init("
        "tp_vertex_plan:\n    dc.layout = *layout;\n    rsx_vertex_fetch_plan_init(")
tp_edit("        if (rsx_vertex_remap_build(\n                &dc.ref_remap, dc.refs, dc.n_refs, &unique_refs)) {"
        "        if (tp_remap_build(\n                &dc.ref_remap, dc.refs, dc.n_refs, &unique_refs)) {")
tp_edit([=[        for (u32 occurrence = 0; occurrence < count; occurrence++)
            indices[write++] = topology_vertex_index(occurrence);]=]
        [=[        if(dc.refs_remapped && tp_copy_triangles(&dc.ref_remap,count,indices))break;
        for (u32 occurrence = 0; occurrence < count; occurrence++)
            indices[write++] = topology_vertex_index(occurrence);]=])
tp_edit("    tp_gpu_start();" [=[    memset(&tp_remap,0,sizeof(tp_remap));
    tp_remap.enabled=getenv("TP_VERTEX_REMAP")!=NULL && !tp_draw_reference;
    tp_remap.check=tp_draw_check;
    memset(&tp_index16,0,sizeof(tp_index16));
    tp_index16.enabled=tp_remap.enabled && getenv("TP_INDEX16") && !strcmp(getenv("TP_INDEX16"),"1");
    if(tp_remap.enabled)fprintf(stderr,"[tp-remap] direct indexing enabled check=%d\n",tp_remap.check);
    tp_gpu_start();]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_remap.enabled && (tp_pose_log || tp_remap.check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-remap] frame=%u draws=%llu refs=%llu fallback=%llu checked=%llu\n",
                g_ld_frames,tp_remap.draws,tp_remap.refs,tp_remap.fallback,tp_remap.checked);
    if(tp_index16.enabled && (tp_pose_log || tp_remap.check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-index16] frame=%u draws=%llu refs=%llu unique=%llu markers=%llu checked=%llu\n",
                g_ld_frames,tp_index16.draws,tp_index16.refs,tp_index16.unique,tp_index16.markers,tp_index16.checked);
    ld_flush(LD_FLUSH_PRESENT);]=])
