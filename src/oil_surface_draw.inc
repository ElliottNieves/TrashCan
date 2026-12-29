/* Inspect original bindings before the separate water-only handling.
 * Keep all diagnostic reads on CPU-side buffers. */
if(tp_oil_surface_mode && tp_skin_enabled && !tp_identity && indexed &&
   sf.zeta_offset==0x06a59000 && sf.color_offset[0]==0x06839000 &&
   vertex_stride==sizeof(tp_water_vertex) && tp_water_shape(uploaded_vertices,n_tri) &&
   ld_vertex_compact_payload() && used_layout.slot_by_attr[0]==0 &&
   used_layout.slot_by_attr[2]==1 && used_layout.slot_by_attr[3]==2 &&
   tp_oil_surface_source.frame==g_ld_frames &&
   tp_oil_surface_source.part==(uploaded_vertices==TP_WATER_FRONT_N) &&
   tp_oil_surface_source.binding &&
   tp_oil_surface_source.binding==dc.fetch_plan.attr[0].stable_base &&
   live_legacy_pso_key()==UINT64_C(0xb6b42c4846e5cf0e)) {
    unsigned same_vb=packet && packet->vertex.BufferLocation==vbv.BufferLocation;
    unsigned same_cb=packet && packet->cb==g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+g.cb_used-CB_BLOCK_ALIGNED;
    if(tp_oil_surface_trace)
        tp_oil_dump(0,&tp_oil_surface_source,vertex_data,m,uploaded_vertices,n_tri,mat.offset,
                    packet!=NULL,same_vb,same_cb);
    #include "oil_surface_apply.inc"
    /* Record the two leading scene anchors separately from the liquid
     * observations. This also covers frames outside the fall trace. */
    if(tp_oil_surface_trace && tp_oil_trace_frame(g_ld_frames)){
        const tp_pose_set *s=&tp_history[tp_history_index];
        static unsigned started;
        if(s->count>=2){
            const u32 h[8]={g_ld_frames,tp_oil_surface_source.request,
                tp_oil_surface_source.kind,tp_oil_surface_source.part,
                (u32)g_ld_current_pso.vp_hash,(u32)((u64)g_ld_current_pso.vp_hash>>32),
                mat.offset,sf.zeta_offset};
            FILE *f=fopen("oil-camera.bin",started?"ab":"wb");
            int ok=f && fwrite(h,sizeof(h),1,f)==1;
            for(unsigned i=0;ok && i<2;++i){
                const tp_observed *a=&s->entries[i];
                ok=fwrite(&a->shader,8,1,f)==1 && fwrite(&a->tex,4,1,f)==1 &&
                   fwrite(&a->depth,4,1,f)==1 && fwrite(a->m,64,1,f)==1 &&
                   fwrite(&tp_pose_links[i],4,1,f)==1;
            }
            if(f && fclose(f))ok=0;
            if(!ok)fprintf(stderr,"[tp-oil-fail] camera frame=%u\n",g_ld_frames);
            else started=1;
        }
    }
}
