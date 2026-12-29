tp_edit("    if (g.srv_ring_used >= SRV_RING_TABLES) {" [=[    if(tp_table_enabled){
        const uint64_t reused=tp_lookup_table(slots);
        if(reused){D3D12_GPU_DESCRIPTOR_HANDLE h={reused};return h;}
    }
    if (g.srv_ring_used >= SRV_RING_TABLES) {]=])
tp_edit("    h.ptr += (u64)base * g.srv_step;\n    return h;" [=[    h.ptr += (u64)base * g.srv_step;
    if(tp_table_enabled)tp_save_table(slots,h.ptr);
    return h;]=])
tp_edit("    tp_prepare_shaders();" [=[    tp_invalidate_tables();
    tp_table_enabled=getenv("TP_TABLE_REUSE")!=NULL;
    tp_prepare_shaders();]=])
tp_edit("g.srv_ring_used = 0;" "g.srv_ring_used = 0; tp_invalidate_tables();")
tp_edit("    if((tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)" [=[    if(tp_table_enabled && tp_pose_log && g_ld_frames%120==0)
        fprintf(stderr,"[tp-tables] frame=%u reused=%llu fresh=%llu\n",g_ld_frames,tp_table_hits,tp_table_misses);
    if((tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)]=])
