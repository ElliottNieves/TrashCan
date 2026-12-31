/* All original draw bindings are still valid. Only the attachments, the
 * tables with produced resources and the display pose can differ. */
if(tp_samples && !tp_queue_this)tp_ms_draw(g.list,0,pso,indexed,n_tri);
if(tp_pose_on){
    tp_pose_next(g_ld_frames);
    tp_draws++;
    const int quarters=tp_banks>=4;
    u8 *tp_pose_upload=quarters?tp_pose_scratch:g.vb_mapped+VERT_BUFFER_SIZE;
    tp_pose_packet immediate;
    tp_pose_packet *packet=tp_queue_this ? &tp_pose_batch.packets[tp_pose_batch.pending] : quarters ? &immediate : NULL;
    if(packet){
        packet->pipeline=pso;
        packet->textures=tp_twin_table(table);
        packet->sampler=stbl;
        packet->cb=tp_bases.cb+g.cb_used-CB_BLOCK_ALIGNED;
        packet->fp=ld_fp_constants_buffered() ?
            tp_bases.ps_cb+ps_cb_offset : 0;
        packet->vertex=vbv;
        packet->index=ibv;
        packet->count=n_tri;
        packet->vp=dvp;
        packet->sc=sc;
        packet->stencil=tp_bind.stencil;
        if(tp_queue_this && tp_pose_batch.coverage){
            // Save the original descriptors before pose-specific changes.
            tp_pose_packet *base=&tp_pose_batch.primary[tp_pose_batch.pending];
            *base=*packet;
            base->textures=table;
        }
    }else{
        D3D12_CPU_DESCRIPTOR_HANDLE colors[4],zd={0};
        colors[0]=tp_twin_rtv(rtv);
        for(u32 r=1;r<n_mrt;r++)colors[r]=tp_twin_rtv(rtv_handle(LD_SWAP_BUFFERS+mrt[r]));
        if(have_dsv)zd=tp_twin_dsv(dsv);
        g.list->lpVtbl->OMSetRenderTargets(g.list,n_mrt,colors,FALSE,have_dsv?&zd:NULL);
        g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,1,tp_twin_table(table));
        if(vtex_mask)g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,3,tp_twin_table(vtex_table));
    }
    rsx_dsp_texture mat;rsx_dsp_get_texture(&g.rsx,0,&mat);
    if(tp_pose_log && mat.offset==0x002f4900){
        if(sf.zeta_offset==0x06a59000)++tp_fry_material[0];
        if(sf.zeta_offset==0x08d39000)++tp_fry_material[1];
        if(sf.zeta_offset==0x07439000)++tp_fry_material[2];
    }
    float pose[48],m[48];
    memcpy(m,(const u8*)g.rsx.constants+4096,sizeof(m));
#ifdef TP_FLICKER_DIAGNOSTIC
    #include "hk_flicker_begin.inc"
#endif
    tp_world_mesh tp_mesh,*tp_geometry=NULL;
    if((tp_world_match || tp_world_trace) && tp_world_pass(sf.zeta_offset,g_ld_current_pso.vp_hash) &&
       (!ld_vertex_compact_payload() || used_layout.slot_by_attr[0]==0)){
        tp_mesh=tp_world_vertices(vertex_data,uploaded_vertices,vertex_stride);
        tp_geometry=&tp_mesh;
    }
    int tp_moved=tp_make_pose_mesh(sf.zeta_offset,mat.offset,g_ld_current_pso.vp_hash,m,pose,tp_geometry);
    if(!tp_moved && !tp_identity && tp_world_match && !sf.zeta_offset && vertex_stride==48 &&
       (uploaded_vertices==4 || uploaded_vertices==32)){
        static int scenery=-1;
        if(scenery<0){
            const char *opt=getenv("TP_SCENERY_CAMERA");
            scenery=opt && !strcmp(opt,"1");
        }
        u32 first=scenery ? tp_scenery_first(tp_world_stage(&tp_history[tp_history_index]),mat.offset) : 0;
        if(first){
            rsx_dsp_vertex_attr pos;
            rsx_dsp_get_vertex_attr(&g.rsx,0,&pos);
            if(tp_scenery_source(first,live_legacy_pso_key(),n_tri,uploaded_vertices,vertex_stride,
                                 rsx_dsp_vertex_data_base_offset(&g.rsx),pos.offset)){
                tp_moved=tp_scenery_camera_pose(&tp_history[tp_history_index],
                     &tp_history[1-tp_history_index],tp_pose_links,m,pose);
                if(tp_moved && tp_pose_log && tp_fall_trace &&
                   pos.offset==first)
                    fprintf(stderr,"[tp-scenery-camera] frame=%u tex=%08x\n",g_ld_frames,mat.offset);
            }
        }
    }
    if(!tp_view_handled){
        if(tp_return_pose(sf.zeta_offset,m,pose))tp_moved=1;
        if(tp_hk_flicker_fix(sf.zeta_offset,mat.offset,g_ld_current_pso.vp_hash,m,tp_moved,pose))tp_moved=1;
        if(tp_hk_pair_fix(sf.zeta_offset,mat.offset,g_ld_current_pso.vp_hash,m,tp_moved,pose,
                          uploaded_vertices,n_tri,vertex_stride))tp_moved=1;
        if(tp_hk_zsync(sf.zeta_offset,mat.offset,g_ld_current_pso.vp_hash,m,tp_moved,pose,
                       uploaded_vertices,n_tri,vertex_stride,vertex_data))tp_moved=1;
        if(tp_hk_zbreak(sf.zeta_offset,mat.offset,g_ld_current_pso.vp_hash,m,tp_moved,pose,
                       uploaded_vertices,n_tri,vertex_stride,vertex_data))tp_moved=1;
    }
    if(tp_moved){
        const u32 off=CB_RING_BYTES+g.cb_used-CB_BLOCK_ALIGNED;
        u8 *b=g.cb_mapped+off;
        tp_cb_upload(b,pso,xf,pose);
        if(packet)packet->cb=tp_bases.cb+off;
        else g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list,0,tp_bases.cb+off);
    }
    if(tp_skin_enabled && !tp_identity && vertex_stride && tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES &&
       (!ld_vertex_compact_payload() || used_layout.slot_by_attr[0]==0) &&
       tp_render_skin(tp_history_index,mat.offset,sf.zeta_offset,g_ld_current_pso.vp_hash,
         vertex_data,uploaded_vertices,vertex_stride,
         ld_vertex_compact_payload()?used_layout.slot_by_attr[8]:8,
         tp_pose_scratch+(quarters?tp_pose_vb:0),
         prim==PRIM_TRIANGLES && dc.refs_remapped && n_tri<=dc.n_source_refs ?
             dc.ref_remap.occurrence_to_unique : NULL,
         prim==PRIM_TRIANGLES && !tp_kinshi_count ? n_tri : 0)){
        /* A matched mesh patches XYZ after copying all vertex attributes.
         * Some passes also read the patched positions for the colour pass.
         * Do that in ordinary cached RAM. Send only the finished, contiguous
         * vertices to the write-combined upload heap. The multi-view path
         * already consumes the scratch range in quarter_draw.inc. */
        if(!quarters)memcpy(tp_pose_upload+tp_pose_vb,tp_pose_scratch,(size_t)draw_vb_bytes);
        D3D12_VERTEX_BUFFER_VIEW skin=vbv;
        skin.BufferLocation=tp_bases.vb+VERT_BUFFER_SIZE+tp_pose_vb;
        if(packet)packet->vertex=skin;
        else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&skin);
        tp_pose_vb+=(u32)draw_vb_bytes;
    }
    if(tp_kinshi_count && tp_kinshi_moving && !indexed &&
       draw_vb_bytes==(u64)tp_kinshi_count*sizeof(tp_kinshi_vertex) &&
       tp_pose_vb+draw_vb_bytes<=TP_SKIN_BYTES){
        // Project again after blending. Blending the already widened quads
        // would thin turning filaments. Keep the original buffer on a cut.
        static tp_kinshi_vertex projected[TP_KINSHI_CAP];
        int n=tp_kinshi_expand(tp_kinshi_mid,tp_moved?pose:m,480,-270,
                               tp_kinshi_width,tp_kinshi_reverse,projected);
        if(n==(int)tp_kinshi_count){
            memcpy(tp_pose_upload+tp_pose_vb,projected,(size_t)draw_vb_bytes);
            D3D12_VERTEX_BUFFER_VIEW lines=vbv;
            lines.BufferLocation=tp_bases.vb+VERT_BUFFER_SIZE+tp_pose_vb;
            static unsigned kinshi_halves;
            if(!kinshi_halves++)fprintf(stderr,"[tp-kinshi] midpoint frame=%u moving=%d\n",
                                        g_ld_frames,tp_kinshi_moving);
            if(packet)packet->vertex=lines;
            else g.list->lpVtbl->IASetVertexBuffers(g.list,0,1,&lines);
            tp_pose_vb+=(u32)draw_vb_bytes;
        }
    }
    #include "overlay_motion.inc"
    #include "water_draw.inc"
    #include "hk_waterline_pose.inc"
#ifdef TP_FLICKER_DIAGNOSTIC
    #include "hk_flicker_end.inc"
#endif
    if(quarters){
        #include "quarter_draw.inc"
    }
    if(tp_queue_this){
        ++tp_pose_batch.pending;
        ++tp_pose_batch.queued;
    }else if(!quarters){
        if(indexed)g.list->lpVtbl->DrawIndexedInstanced(g.list,n_tri,1,0,0,0);
        else g.list->lpVtbl->DrawInstanced(g.list,n_tri,1,0,0);
    }
    if(tp_samples && !tp_queue_this && !quarters)tp_ms_draw(g.list,1,pso,indexed,n_tri);
}
