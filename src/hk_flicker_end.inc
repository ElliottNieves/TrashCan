#undef tp_cb_upload
if(tp_hkf_file){
    u32 count=tp_history[tp_history_index].count;
    int link=(count==tp_hkf_count+1 && count<=4096 && (tp_world_match || tp_fall_trace))
        ?tp_pose_links[count-1]:0;
    u64 key=live_legacy_pso_key(),shader=g_ld_current_pso.vp_hash;
    rsx_dsp_vertex_attr pos;
    rsx_dsp_get_vertex_attr(&g.rsx,0,&pos);
    u32 flags=(packet!=NULL) | ((tp_pose_vb!=tp_hkf_vb)<<1) | (!!tp_moved<<2)
        | ((tp_pan.state>0)<<3) | (tp_hkf_uploads<<8);
    if(packet){
        u64 cb_orig=g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+g.cb_used-CB_BLOCK_ALIGNED;
        if(packet->cb!=cb_orig+(tp_hkf_uploads?CB_RING_BYTES:0u))flags|=16;
        /* The shared pose allocation also backs overlay fragment constants.
         * A counter advance does not imply a vertex binding changed. */
        if(packet->fp!=tp_hkf_fp)flags|=64;
        if((packet->vertex.BufferLocation!=vbv.BufferLocation || packet->fp!=tp_hkf_fp)!=
            (tp_pose_vb!=tp_hkf_vb))flags|=32;
    }
    struct {u32 hdr[20];float now[16],display[16],model[16],vertex[4];} record={
        {0x484b4631u,g_ld_frames,tp_hkf_request,tp_draws,sf.zeta_offset,sf.color_offset[0],
         mat.offset,(u32)shader,(u32)(shader>>32),uploaded_vertices,n_tri,vertex_stride,
         tp_hkf_count,count,(u32)link,flags,pos.offset,rsx_dsp_vertex_data_base_offset(&g.rsx),
         (u32)key,(u32)(key>>32)}};
    _Static_assert(sizeof(record)==288,"flicker record size");
    memcpy(record.now,m,64);
    memcpy(record.display,tp_hkf_uploads?tp_hkf_view:m,64);
    memcpy(record.model,m+16,64);
    if(vertex_data && uploaded_vertices && vertex_stride>=16)memcpy(record.vertex,vertex_data,16);
    if(tp_hkf_mesh && count==tp_hkf_count+1 && count<=4096 && tp_geometry &&
       sf.zeta_offset==0x08d39000 && shader==UINT64_C(0x9a132be93c06f985)){
        struct {u32 frame,draw;tp_world_mesh mesh;} item={g_ld_frames,tp_draws,*tp_geometry};
        _Static_assert(sizeof(item)==44,"flicker geometry size");
        if(fwrite(&item,sizeof(item),1,tp_hkf_mesh)!=1){
            fclose(tp_hkf_mesh);
            tp_hkf_mesh=NULL;
            fprintf(stderr,"[tp-flicker] mesh write failed\n");
        }
    }
    if(fwrite(&record,sizeof(record),1,tp_hkf_file)!=1){
        fprintf(stderr,"[tp-flicker] write failed\n");
        fclose(tp_hkf_file);
        if(tp_hkf_mesh)fclose(tp_hkf_mesh);
        tp_hkf_mesh=tp_hkf_capture=NULL;
        tp_hkf_enabled=0;
    }
}
