static tp_water_point tp_point_mid[1536];
u32 tp_point_mid_count=0;
float tp_point_camera[16];
int tp_point_camera_changed=0;
u32 tp_oil_expanded=0;
/* The water and oil programs have the same VP, FP and point size, but
 * different colour-write state and render targets. Oil also requires an
 * exact completed oil record. Keep the original composite shaders. */
if(tp_water_trace.points && prim==1 && dc.n_source_refs==256 && dc.n_verts==256 &&
   !dc.refs_remapped && !dc.n_cuts && ld_vertex_compact_payload() &&
   used_layout.count==1 && used_layout.slot_by_attr[0]==0 && used_layout.stride==16 &&
   dc.compact_verts && rsx_dsp_reg(&g.rsx,0x1ee0)==0x40800000 &&
   !rsx_dsp_reg(&g.rsx,0x1ee4) && !rsx_dsp_reg(&g.rsx,0x1ee8) &&
   rsx_dsp_reg(&g.rsx,0x1ff4)==0x20) {
    const u64 point_key=live_legacy_pso_key();
    rsx_dsp_surface dst;
    rsx_dsp_get_surface(&g.rsx,&dst);
    int oil=tp_drop_oil_program(tp_water_trace.oil_points,tp_drop_group,point_key,
                                dst.color_offset[0],dst.zeta_offset);
    if(oil || (point_key==UINT64_C(0xa4abf62bca5efc24) &&
        ((dst.color_offset[0]==0x081f9000 && dst.zeta_offset==0x083d9000) ||
         (dst.color_offset[0]==0x07e39000 && dst.zeta_offset==0x08019000)))) {
        rsx_dsp_viewport pv;
        rsx_dsp_get_viewport(&g.rsx,&pv);
        render_state_t state;
        decode_render_state(&state);
        float matrix[16];
        memcpy(matrix,(const u8*)g.rsx.constants+4096,sizeof(matrix));
        static tp_water_point expanded[1536]; /* single renderer, copied before use */
        int ccw=(state.front_face==0x0901) ^ (state.cull_enable && state.cull_face==0x0404);
        static tp_water_point_history history[TP_DROP_GROUPS];
        tp_water_point_history *h = tp_drop_group>=0 && tp_skin_enabled && !tp_identity &&
            tp_water_trace.drop_motion ? &history[tp_drop_group] : NULL;
        const tp_water_point_history *prev=h && h->request && h->request+1==tp_drop_epoch ? h : NULL;
        unsigned moves=0;
        u32 n=tp_drop_quads(expanded,dc.compact_verts,matrix,pv.scale[0],pv.scale[1],ccw,
                            prev,tp_point_mid,&moves,tp_point_camera,&tp_point_camera_changed);
#ifdef TP_FLICKER_DIAGNOSTIC
        #include "hk_flicker_points.inc"
#endif
        if(h) {
            h->request=tp_drop_epoch;
            memcpy(h->matrix,matrix,sizeof(matrix));
            memcpy(h->positions,dc.compact_verts,sizeof(h->positions));
        }
        if (tp_water_trace.mode && (n || g_ld_frames==1770)) {
            static unsigned seen=0;
            if(n || !seen++)
                fprintf(stderr,"[tp-%s-quads] frame=%u pts=%u vp=%.5g,%.5g depth=%u/%u/%x cull=%u/%x/%x group=%d mid=%u\n",
                        oil?"oil":"water",g_ld_frames,n/6,pv.scale[0],pv.scale[1],state.depth_test,state.depth_write,
                        state.depth_func,state.cull_enable,state.cull_face,state.front_face,tp_drop_group,moves);
        }
        if(n && reserve_compact_vertices((u64)n*16)) {
            /* Preserve the original diagnostic sample before expanding it. */
            #include "water_points.inc"
            memcpy(dc.compact_verts,expanded,(size_t)n*16);
            dc.n_source_refs=dc.n_verts=n;
            prim=PRIM_TRIANGLES;
            if(oil)tp_oil_expanded=n;
            if(moves || tp_point_camera_changed)tp_point_mid_count=n;
        }
    }
}
