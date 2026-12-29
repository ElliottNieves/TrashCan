/* Display-only water. The original draw has already been submitted.
 * Support deferred pose packets and immediate twin draws alike. */
if(tp_oil_expanded && tp_water_trace.mode){
    fprintf(stderr,"[tp-oil-submit] frame=%u group=%d pts=%u vertices=%u count=%u "
                   "mid_vertices=%u packet=%d\n",g_ld_frames,tp_drop_group,tp_oil_expanded/6,
                   uploaded_vertices,n_tri,tp_point_mid_count,packet!=NULL);
}
if(tp_point_mid_count && tp_point_mid_count==uploaded_vertices &&
   draw_vb_bytes==(u64)tp_point_mid_count*sizeof(tp_water_point) &&
   tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES) {
    memcpy(tp_pose_upload+tp_pose_vb,tp_point_mid,(size_t)draw_vb_bytes);
    D3D12_VERTEX_BUFFER_VIEW drops=vbv;
    drops.BufferLocation=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+tp_pose_vb;
    if(packet)packet->vertex=drops;
    else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&drops);
    if(tp_point_camera_changed){
        /* Bind camera and geometry together, on the display-only twin.
         * A ring allocation failure above retains both original bindings. */
        memcpy(pose,m,sizeof(pose));
        memcpy(pose,tp_point_camera,sizeof(tp_point_camera));
        const u32 off=CB_RING_BYTES+g.cb_used-CB_BLOCK_ALIGNED;
        tp_cb_upload(g.cb_mapped+off,pso,xf,pose);
        if(packet)packet->cb=g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+off;
        else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,0,g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+off);
        if(tp_water_trace.mode){
            static u32 cameras;
            ++cameras;
            if(!(cameras&(cameras-1)))fprintf(stderr,"[tp-liquid-camera] frame=%u group=%d "
                    "vertices=%u count=%u packet=%d\n",g_ld_frames,tp_drop_group,
                    uploaded_vertices,cameras,packet!=NULL);
        }
    }
    tp_pose_vb+=(u32)draw_vb_bytes;
}
if (tp_water_trace.mode == 2 &&
    (g_ld_frames==1690 || g_ld_frames==1770 || g_ld_frames==1860 || g_ld_frames==2100)) {
    /* Trace the actual consumers of the 640x360 droplet attachments.
     * An inherited enabled descriptor alone does not prove a shader read. */
    for (u32 unit=0;unit<16;unit++) if(texture_mask & (1u<<unit)) {
        rsx_dsp_texture t;
        rsx_dsp_get_texture(&g.rsx,unit,&t);
        if (t.offset != 0x081f9000 && t.offset != 0x083d9000 &&
            t.offset != 0x08979000 && t.offset != 0x08b59000 &&
            t.offset != 0x07e39000 && t.offset != 0x08019000 &&
            t.offset != 0x085b9000 && t.offset != 0x08799000)continue;
        static u64 seen[64];
        static u32 seen_count;
        u64 key=live_legacy_pso_key();
        u32 i=0;
        while(i<seen_count && seen[i]!=key)++i;
        if(i==seen_count && i<64) {
            seen[seen_count++]=key;
            u32 loc, off=rsx_dsp_fragment_program(&g.rsx,&loc);
            const u8 *code=guest_ptr(loc,off,16);
            u32 size=code?rsx_fp_program_size(code,0x10000):0;
            if(size && (code=guest_ptr(loc,off,size))!=NULL) {
                char name[80];
                snprintf(name,sizeof(name),"water-pass-%016llx.fp.bin",(unsigned long long)key);
                FILE *f=fopen(name,"wb");
                if(f){fwrite(code,1,size,f);fclose(f);}
            }
        }
        fprintf(stderr,"[tp-water-pass] frame=%u key=%016llx ctrl=%08x unit=%u src=%08x "
            "size=%ux%u fmt=%02x slot=%u dst=%08x depth=%08x vertices=%u\n",
            g_ld_frames,(unsigned long long)key,rsx_dsp_shader_control(&g.rsx),
            unit,t.offset,t.width,t.height,t.format,slots[unit],sf.color_offset[0],
            sf.zeta_offset,uploaded_vertices);
    }
}
#include "oil_surface_draw.inc"
if (tp_skin_enabled && !tp_identity && indexed && sf.zeta_offset == 0x06a59000 &&
    sf.color_offset[0] == 0x06839000 && vertex_stride == sizeof(tp_water_vertex) &&
    tp_water_shape(uploaded_vertices,n_tri) && ld_vertex_compact_payload() &&
    used_layout.slot_by_attr[0] == 0 && used_layout.slot_by_attr[2] == 1 &&
    used_layout.slot_by_attr[3] == 2 && tp_pose_vb+draw_vb_bytes <= TP_SKIN_BYTES &&
    live_legacy_pso_key() == UINT64_C(0xb6b42c4846e5cf0e)) {
    static int enabled = -1, surface_camera;
    static tp_water_previous water_history[2];
    static unsigned matched[2];
    if (enabled < 0) {
        const char *opt = getenv("TP_WATER_MOTION");
        enabled = !opt || strcmp(opt,"0");
        opt = getenv("TP_SURFACE_CAMERA");
        surface_camera = opt && !strcmp(opt,"1");
    }
    if (enabled) {
        unsigned part = uploaded_vertices == TP_WATER_FRONT_N;
        float y[3] = {0};
        if (tp_water_trace.mode == 2 &&
            (g_ld_frames/2 == 885 || g_ld_frames/2 == 1385)) {
            char path[80];
            snprintf(path,sizeof(path),"water-vb-%u-%s.bin",g_ld_frames,tp_water_part(part));
            FILE *f = fopen(path,"wb");
            if (f) {
                fwrite(vertex_data,sizeof(tp_water_vertex),uploaded_vertices,f);
                fclose(f);
            }
        }
        int oil_check=tp_oil_surface_mode==1 && tp_oil_surface_trace &&
            tp_oil_trace_frame(g_ld_frames) && tp_oil_surface_source.frame==g_ld_frames &&
            tp_oil_surface_source.kind==TP_OIL_WATER && tp_oil_surface_source.part==part &&
            tp_oil_surface_source.binding==dc.fetch_plan.attr[0].stable_base;
        int water_camera=0;
        void *water_upload=tp_pose_upload+tp_pose_vb;
        const int profile=hk_line_enabled && !part && tp_world_match &&
             tp_world_stage(&tp_history[tp_history_index])==0x0013e900;
        void *half_grid=oil_check?(void*)tp_oil_check_vertices:
                        profile?(void*)hk_line_scratch:water_upload;
        int moved = tp_water_half(&water_history[part],g_ld_frames,uploaded_vertices,
                                  vertex_data,half_grid,y);
        if (moved) {
            if(oil_check || profile)memcpy(water_upload,half_grid,(size_t)draw_vb_bytes);
            D3D12_VERTEX_BUFFER_VIEW water = vbv;
            water.BufferLocation = g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+tp_pose_vb;
            if (packet) packet->vertex = water;
            else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&water);
            tp_pose_vb += (u32)draw_vb_bytes;
            unsigned count = ++matched[part];
            if ((tp_pose_log && !(count & (count-1))) ||
                (tp_water_trace.mode && g_ld_frames >= 1440 && g_ld_frames <= 3240))
                fprintf(stderr,"[tp-water-motion] frame=%u part=%s matched=%u y=%.9g,%.9g,%.9g packet=%d\n",
                        g_ld_frames,tp_water_part(part),count,y[0],y[1],y[2],packet!=NULL);
        }
        /* A stationary visible wave still needs the camera's midpoint.
         * The previous real vertices and both depth anchors were checked
         * independently. Never alter the guest or the original CB. */
        if (surface_camera && tp_world_match && water_history[part].visible_pair &&
            tp_surface_camera_pose(&tp_history[tp_history_index],&tp_history[1-tp_history_index],
                                   tp_pose_links,m,pose,tp_oil_surface_mode==1 &&
                                   tp_oil_camera_frame[part]==g_ld_frames)) {
            water_camera=1;
            const u32 off=CB_RING_BYTES+g.cb_used-CB_BLOCK_ALIGNED;
            tp_cb_upload(g.cb_mapped+off,pso,xf,pose);
            if (packet) packet->cb=g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+off;
            else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,0,g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+off);
            if (tp_pose_log || tp_water_trace.mode) {
                static unsigned corrected[2];
                unsigned count=++corrected[part];
                if (tp_fall_trace || !(count & (count-1)))
                    fprintf(stderr,"[tp-surface-camera] frame=%u part=%s count=%u wave=%d packet=%d\n",
                            g_ld_frames,tp_water_part(part),count,moved,packet!=NULL);
            }
        }
        if(profile)hk_line_capture(vertex_data,moved?half_grid:vertex_data,
                                   m,water_camera?pose:m,g_ld_frames);
        if(oil_check)
            tp_oil_dump(1,&tp_oil_surface_source,moved?(const void*)tp_oil_check_vertices:vertex_data,
                        water_camera?pose:m,uploaded_vertices,n_tri,mat.offset,packet!=NULL,
                        packet && packet->vertex.BufferLocation==vbv.BufferLocation,
                        packet && packet->cb==g.cb->lpVtbl->GetGPUVirtualAddress(g.cb)+g.cb_used-CB_BLOCK_ALIGNED);
    }
}
