/* Offline diagnostic only. tap files are keyed by 2*request-midpoint.
 * Record CPU upload inputs before the draw, never read back mapped VRAM. */
{
    static int overlay_trace=-1,panel_trace,fade_trace;
    static FILE *overlay_file;
    static u32 overlay_frame,overlay_ordinal,overlay_first=1710,overlay_last=1830;
    static u32 overlay_period,overlay_span=4,overlay_primary;
    if(overlay_trace<0){
        panel_trace=getenv("TP_TRACE_PANEL")!=NULL;
        fade_trace=getenv("TP_TRACE_FADE")!=NULL;
        overlay_trace=getenv("TP_TRACE_OVERLAY")!=NULL;
        if(overlay_trace){
            const char *env;
            if((env=getenv("TP_OVERLAY_FIRST")))overlay_first=(u32)strtoul(env,NULL,10);
            if((env=getenv("TP_OVERLAY_LAST")))overlay_last=(u32)strtoul(env,NULL,10);
            if((env=getenv("TP_OVERLAY_PERIOD")))overlay_period=(u32)strtoul(env,NULL,10);
            if((env=getenv("TP_OVERLAY_SPAN")))overlay_span=(u32)strtoul(env,NULL,10);
            overlay_primary=getenv("TP_OVERLAY_PRIMARY")!=NULL;
        }
    }
    if(fade_trace && !sf.zeta_offset && n_tri==6 && uploaded_vertices==4 && g.fp_constants.count){
        u32 flip=cellGcm_flip_request_count();
        if(flip>=overlay_first && flip<=overlay_last && sf.color_offset[0]==0x06f19000){
            static FILE *out;
            if(!out)out=fopen("fade.bin","wb");
            if(out && g.fp_constants.count<=256){
                u64 key=live_legacy_pso_key();
                u32 data[]={flip,g_ld_frames,(u32)key,(u32)(key>>32),g.fp_constants.count,
                            ld_fp_constants_buffered(),sf.color_offset[0],vertex_stride};
                fwrite(data,sizeof(data),1,out);
                fwrite(g.fp_constants.values,16,g.fp_constants.count,out);
                if(!(flip&7))fflush(out);
            }
        }
    }
    if(panel_trace && sf.zeta_offset==0x06a59000 && n_tri==6 && g.fp_constants.count==27){
        rsx_dsp_texture t0,t1,t2;
        rsx_dsp_get_texture(&g.rsx,0,&t0);
        rsx_dsp_get_texture(&g.rsx,1,&t1);
        rsx_dsp_get_texture(&g.rsx,2,&t2);
        if(t0.width==256 && t0.height==32){
            float params[20];
            memcpy(params,g.fp_constants.values,sizeof(params));
            fprintf(stderr,"[tp-panel] frame=%u request=%u key=%016llx vp=%016llx stride=%u n=%u tex=%08x/%x,%08x/%x,%08x/%x phase=%.8g,%.8g,%.8g\n",
                g_ld_frames,cellGcm_flip_request_count(),(unsigned long long)g_ld_current_pso.key,
                (unsigned long long)g_ld_current_pso.vp_hash,vertex_stride,uploaded_vertices,
                t0.offset,t0.format,t1.offset,t1.format,t2.offset,t2.format,params[2],params[14],params[19]);
        }
    }
    if(overlay_trace && ((!overlay_primary && !sf.zeta_offset) || sf.color_offset[0]==0x06f19000)){
        u32 request=cellGcm_flip_request_count();
        if(request>overlay_last){
            if(overlay_file)fclose(overlay_file);
            overlay_file=NULL;
            overlay_trace=0;
        }else if(request>=overlay_first && (!overlay_period || (request-overlay_first)%overlay_period<overlay_span) &&
                 vertex_data && uploaded_vertices && uploaded_vertices<=4096 &&
                 vertex_stride>=16 && vertex_stride<=256 && !(vertex_stride&15)){
            if(!overlay_file)overlay_file=fopen("overlay.bin","wb");
            if(overlay_frame!=g_ld_frames){overlay_frame=g_ld_frames;overlay_ordinal=0;}
            rsx_dsp_texture ot;
            rsx_dsp_get_texture(&g.rsx,0,&ot);
            rsx_dsp_vertex_attr pos;
            rsx_dsp_get_vertex_attr(&g.rsx,0,&pos);
            u64 key=live_legacy_pso_key(),shader=g_ld_current_pso.vp_hash;
            u32 hdr[32]={0x4f564c31u,g_ld_frames,request,overlay_ordinal++,
                sf.color_offset[0],sf.zeta_offset,sf.clip_w,sf.clip_h,
                n_tri,uploaded_vertices,vertex_stride,indexed,
                ot.offset,ot.width,ot.height,ot.format,
                (u32)key,(u32)(key>>32),(u32)shader,(u32)(shader>>32),
                prim,ot.enabled,sf.aa_sx,sf.aa_sy,target,pos.offset,
                rsx_dsp_vertex_data_base_offset(&g.rsx),ot.remap};
            for(u32 k=0;k<16;k++){
                u32 slot=ld_vertex_compact_payload()?(u32)used_layout.slot_by_attr[k]:k;
                hdr[28+k/4]|=(slot&255u)<<((k&3u)*8);
            }
            float rect[4]={vp.scale[0],vp.scale[1],vp.translate[0],vp.translate[1]};
            if(!overlay_file || !fwrite(hdr,sizeof(hdr),1,overlay_file) ||
               !fwrite(rect,sizeof(rect),1,overlay_file) ||
               !fwrite(g.rsx.constants,8192,1,overlay_file) ||
               !fwrite(vertex_data,(size_t)draw_vb_bytes,1,overlay_file)){
                if(overlay_file)fclose(overlay_file);
                overlay_file=NULL;
                overlay_trace=0;
                fprintf(stderr,"[tp-overlay] trace write failed\n");
            }
        }
    }
}
