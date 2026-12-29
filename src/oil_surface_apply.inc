/* Called only for the completed oil record. The normal render has already
 * been submitted. Touch only the twin's private VB and constant ring. */
if(tp_oil_surface_mode==1 && tp_oil_surface_source.kind==TP_OIL_MESH){
    static tp_oil_history oil_history[2];
    const unsigned layer_part=tp_oil_surface_source.part;
    tp_oil_camera_frame[layer_part]=0;
    const int capture=tp_oil_surface_trace && tp_oil_trace_frame(g_ld_frames);
    if(same_vb && same_cb && draw_vb_bytes==(u64)uploaded_vertices*sizeof(tp_water_vertex) &&
       tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES){
        void *upload=tp_pose_upload+tp_pose_vb;
        void *target=capture?(void*)tp_oil_check_vertices:upload;
        float center[3]={0};
        int sample=tp_oil_half(&oil_history[layer_part],&tp_oil_surface_source,uploaded_vertices,
                               vertex_data,target,center);
        int wave=sample==TP_OIL_MOVING;
        if(wave){
            if(capture)memcpy(upload,target,(size_t)draw_vb_bytes);
            packet->vertex=vbv;
            packet->vertex.BufferLocation=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+
                VERT_BUFFER_SIZE+tp_pose_vb;
            tp_pose_vb+=(u32)draw_vb_bytes;
        }
        int camera=sample!=TP_OIL_NO_PAIR && tp_oil_camera_active && tp_world_match &&
            tp_surface_camera_pose(&tp_history[tp_history_index],&tp_history[1-tp_history_index],
                                   tp_pose_links,m,pose,1);
        if(camera){
            const u32 off=CB_RING_BYTES+g.cb_used-CB_BLOCK_ALIGNED;
            tp_cb_upload(g.cb_mapped+off,pso,xf,pose);
            packet->cb=g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+off;
            /* In 033858 every oil part precedes its water partner. Only
             * allow the partner's Stage 4 camera when oil did bind it. */
            tp_oil_camera_frame[layer_part]=g_ld_frames;
        }
        if(capture){
            tp_oil_dump(1,&tp_oil_surface_source,wave?target:vertex_data,camera?pose:m,
                uploaded_vertices,n_tri,mat.offset,1,
                packet->vertex.BufferLocation==vbv.BufferLocation,
                packet->cb==g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+g.cb_used-CB_BLOCK_ALIGNED);
        }
        if(sample && (tp_oil_surface_trace || tp_water_trace.mode || tp_pose_log)){
            static unsigned matches[2];
            unsigned count=++matches[layer_part];
            if(!(count&(count-1)))fprintf(stderr,
                "[tp-oil-motion] frame=%u part=%u matches=%u wave=%d camera=%d y=%.9g,%.9g,%.9g\n",
                g_ld_frames,layer_part,count,wave,camera,center[0],center[1],center[2]);
        }
    }else if(capture)fprintf(stderr,"[tp-oil-fail] no isolated binding frame=%u part=%u\n",
                            g_ld_frames,layer_part);
}
