const void *tp_fp_endpoint=g.fp_constants.values;
float tp_fade_display[8];
/* Display pose only. Never alter the original binding, game constants,
 * material, item count, timing, or the geometry of any 3D draw. */
if(!tp_identity && !sf.zeta_offset && sf.color_offset[0]==0x06f19000 &&
   g_ld_current_pso.vp_hash==UINT64_C(0x4cd03eaa1d182d93) && indexed &&
   ((prim==6 && ((n_tri==6 && uploaded_vertices==4) || (n_tri==384 && uploaded_vertices==130))) ||
    (prim==8 && n_tri==384 && uploaded_vertices==256)) &&
   vertex_stride==sizeof(tp_label_vertex) && mat.enabled && (mat.format==0x87 || mat.format==0x88 ||
       (mat.format==0x86 && mat.width==512 && mat.height==128 && uploaded_vertices==4)) &&
   vp.scale[0]==480 && vp.scale[1]==-270 && vp.translate[0]==480 && vp.translate[1]==270 &&
   ld_vertex_compact_payload() && used_layout.slot_by_attr[0]==0 &&
   used_layout.slot_by_attr[3]==1 && used_layout.slot_by_attr[8]==2){
    static int enabled=-1;
    static tp_label_history history;
    static unsigned matched[TP_UI_COUNT];
    if(enabled<0){
        const char *opt=getenv("TP_OVERLAY_MOTION");
        enabled=opt && !strcmp(opt,"1");
    }
    if(enabled && tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES &&
       live_legacy_pso_key()==UINT64_C(0xe2b5c113fb78f8f9)){
        tp_overlay_draw draw={mat.offset,mat.width,mat.height,uploaded_vertices,mat.format};
        int kind=tp_ui_pose(&history,g_ld_frames,cellGcm_flip_request_count(),tp_history_index,
                            draw,vertex_data,tp_pose_upload+tp_pose_vb);
        if(kind){
            D3D12_VERTEX_BUFFER_VIEW label=vbv;
            label.BufferLocation=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+tp_pose_vb;
            if(packet)packet->vertex=label;
            else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&label);
            tp_pose_vb+=(u32)draw_vb_bytes;
            if(tp_pose_log || kind==TP_UI_RESULT || kind==TP_UI_STAGE){
                unsigned n=++matched[kind];
                if(!(n&(n-1)))
                    fprintf(stderr,"[tp-label] frame=%u tex=%08x matched=%u kind=%d\n",g_ld_frames,mat.offset,n,kind);
            }
        }
    }
}

if(!tp_identity && !sf.zeta_offset && sf.color_offset[0]==0x06f19000 &&
   (vertex_stride==32 || vertex_stride==48) && ld_vertex_compact_payload() &&
   used_layout.slot_by_attr[0]==0 && used_layout.slot_by_attr[3]==1 &&
   draw_vb_bytes==(u64)vertex_stride*uploaded_vertices && tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES){
    static int enabled=-1;
    if(enabled<0){const char *opt=getenv("TP_OVERLAY_MOTION");enabled=opt && !strcmp(opt,"1");}
    if(enabled){
        void *dst=tp_pose_upload+tp_pose_vb;
        int changed=0;
        if(n_tri==6 && (uploaded_vertices==4 || uploaded_vertices==6)){
            changed=tp_veil_half(g_ld_frames,tp_history_index,g_ld_current_pso.key,
                                 vertex_stride,uploaded_vertices,vertex_data,dst);
            if(changed)tp_white_fade=1;
        }
        if(!changed && vertex_stride==48 && used_layout.slot_by_attr[8]==2 &&
           g_ld_current_pso.vp_hash==UINT64_C(0x4cd03eaa1d182d93) &&
           mat.enabled && mat.format>=0x86 && mat.format<=0x88 &&
           (n_tri*2==uploaded_vertices*3 || (n_tri==6 && uploaded_vertices==6))){
            tp_overlay_draw draw={mat.offset,mat.width,mat.height,uploaded_vertices,mat.format};
            changed=uploaded_vertices==6?
                tp_swing_expanded(g_ld_frames,tp_history_index,g_ld_current_pso.key,draw,vertex_data,dst):
                tp_swing_half(g_ld_frames,tp_history_index,g_ld_current_pso.key,draw,vertex_data,dst);
        }
        if(changed){
            D3D12_VERTEX_BUFFER_VIEW view=vbv;
            view.BufferLocation=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+tp_pose_vb;
            if(packet)packet->vertex=view;
            else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&view);
            tp_pose_vb+=(u32)draw_vb_bytes;
        }
    }
}

if(!tp_identity && !sf.zeta_offset && sf.color_offset[0]==0x06f19000 &&
   n_tri==6 && (uploaded_vertices==4 || uploaded_vertices==6) && vertex_stride>=16 &&
   (!ld_vertex_compact_payload() || used_layout.slot_by_attr[0]==0) &&
   g.fp_constants.count==1 && ld_fp_constants_buffered()){
    static int enabled=-1;
    if(enabled<0){const char *opt=getenv("TP_OVERLAY_MOTION");enabled=opt && !strcmp(opt,"1");}
    const u64 key=live_legacy_pso_key();
    const u32 offset=(tp_pose_vb+255u)&~255u;
    if(enabled && offset+256<=TP_SKIN_BYTES &&
       (key==UINT64_C(0x6204798c8b833867) || key==UINT64_C(0xc7f812e46d65d107)) &&
       tp_solid_half(g_ld_frames,tp_history_index,key==UINT64_C(0xc7f812e46d65d107),
                     vertex_data,uploaded_vertices,vertex_stride,g.fp_constants.values,
                     &g.fp_alpha_ref,tp_pose_upload+offset)){
        D3D12_GPU_VIRTUAL_ADDRESS fp=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+offset;
        if(packet)packet->fp=fp;
        else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,4,fp);
        tp_pose_vb=offset+256;
        tp_white_fade=1;
    }
}

if(!tp_identity && !sf.zeta_offset && sf.color_offset[0]==0x06f19000 &&
   n_tri==6 && vertex_stride==32 &&
   ((indexed && prim==6 && uploaded_vertices==4) ||
    (prim==PRIM_TRIANGLES && (uploaded_vertices==4 || uploaded_vertices==6))) &&
   g.fp_constants.count==2 && ld_fp_constants_buffered() &&
   g_ld_current_pso.vp_hash==UINT64_C(0x612fb0cedcfe7b97) &&
   mat.enabled && mat.width*9==mat.height*16 && mat.format==0xba){
    static int enabled=-1;
    static tp_fade_history previous[2];
    static tp_white_clock white;
    float tone; memcpy(&tone,g.fp_constants.values,sizeof tone);
    if(enabled<0){
        const char *opt=getenv("TP_OVERLAY_MOTION");
        enabled=opt && !strcmp(opt,"1");
    }
    u32 pos=(tp_pose_vb+255u)&~255u;
    if(enabled && tone==1 && pos+256<=TP_SKIN_BYTES){
        memcpy(tp_fade_display,g.fp_constants.values,sizeof tp_fade_display);
        if(tp_white_step(&white,g_ld_frames,tp_history_index,tp_fade_display,tp_menu_room()==1)){
            // This draw has a unique, buffered CB allocation. The list is
            // still being recorded. Never read back from the upload heap.
            memcpy(g.ps_cb_mapped+ps_cb_offset+12,tp_fade_display+3,4);
            tp_fp_endpoint=tp_fade_display;
        }
        if(tp_pose_log && white.phase && white.length==90)
            fprintf(stderr,"[tp-white] frame=%u raw=%u phase=%u\n",g_ld_frames,white.raw,white.phase);
    }
    if(enabled && pos+256<=TP_SKIN_BYTES &&
       tp_fade_half(&previous[tone==1],g_ld_frames,cellGcm_flip_request_count(),tp_history_index,
                    tp_fp_endpoint,&g.fp_alpha_ref,tp_pose_upload+pos)){
        D3D12_GPU_VIRTUAL_ADDRESS fp=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+pos;
        if(packet)packet->fp=fp;
        else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,4,fp);
        tp_pose_vb=pos+256;
        tp_white_fade=1;
        if(tp_pose_log)fprintf(stderr,"[tp-fade-half] frame=%u req=%u tone=%.0f alpha=%.6f delta=%.6f\n",
            g_ld_frames,cellGcm_flip_request_count(),tone,previous[tone==1].opacity,previous[tone==1].step);
    }
}

if(!tp_identity && sf.zeta_offset==0x06a59000 && n_tri==6 && uploaded_vertices==4 &&
   g.fp_constants.count==27 && ld_fp_constants_buffered() &&
   g_ld_current_pso.key==UINT64_C(0xfe2ae85e2109f342) &&
   g_ld_current_pso.vp_hash==UINT64_C(0x7ae4a43afca7f832) &&
   mat.enabled && mat.width==256 && mat.height==32 && mat.format==0x86){
    static int enabled=-1;
    static tp_panel_history previous;
    static unsigned matched;
    if(enabled<0){
        const char *opt=getenv("TP_OVERLAY_MOTION");
        enabled=opt && !strcmp(opt,"1");
    }
    // This upload buffer supports both vertex and constant views.
    // Reserve a disjoint, 256-aligned 512-byte block in the pose range.
    u32 pos=(tp_pose_vb+255u)&~255u;
    if(enabled && pos+512<=TP_SKIN_BYTES){
        rsx_dsp_texture old_name,new_name;
        rsx_dsp_get_texture(&g.rsx,1,&old_name);
        rsx_dsp_get_texture(&g.rsx,2,&new_name);
        if(old_name.enabled && (old_name.format==0x86 || old_name.format==0xa5) && old_name.width==256 && old_name.height==32 &&
           new_name.enabled && (new_name.format==0xa5 || new_name.format==0x86) && new_name.width==256 && new_name.height==32 &&
           tp_panel_half(&previous,g_ld_frames,cellGcm_flip_request_count(),tp_history_index,
                         mat.offset,old_name.offset,new_name.offset,g.fp_constants.values,
                         &g.fp_alpha_ref,tp_pose_upload+pos)){
            D3D12_GPU_VIRTUAL_ADDRESS fp=g.vb->lpVtbl->GetGPUVirtualAddress(g.vb)+VERT_BUFFER_SIZE+pos;
            if(packet)packet->fp=fp;
            else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,4,fp);
            tp_pose_vb=pos+512;
            if(tp_pose_log){
                unsigned n=++matched;
                if(!(n&(n-1)))fprintf(stderr,"[tp-panel-half] frame=%u matched=%u\n",g_ld_frames,n);
            }
        }
    }
}

