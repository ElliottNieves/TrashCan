    /* Inspect the real RSX attachments and texture bindings. Never read back
       during normal play. One representative frame per benchmark scene. */
    {
        static int trace=-1;
        if(trace<0)trace=getenv("TP_PASS_TRACE")!=NULL;
        if(g_ld_frames==2160 && (sf.color_offset[0]==0x02708400 || sf.color_offset[0]==0x02688400 ||
            sf.color_offset[0]==0x02608400 || sf.color_offset[0]==0x06f19000) && getenv("TP_TRACE_FLUID")){
            render_state_t state;
            decode_render_state(&state);
            rsx_dsp_texture tex;
            rsx_dsp_get_texture(&g.rsx,0,&tex);
            fprintf(stderr,"[tp-fluid-render] key=%016llx n=%u dst=%08x t0=%08x pitch=%u mask=%x blend=%u %x/%x %x/%x eq=%x/%x\n",
                   (unsigned long long)live_legacy_pso_key(), n_tri,sf.color_offset[0],tex.offset,
                   sf.color_pitch[0],state.color_mask,state.blend_enable,state.sf_rgb,state.df_rgb,
                   state.sf_a,state.df_a,state.eq_rgb,state.eq_a);
        }
        if(trace && (g_ld_frames==800 || g_ld_frames==1120 || g_ld_frames==1640)){
            static FILE *fp;
            static u64 previous;
            static u32 dest=~0u;
            if(!fp)fp=fopen("passes.txt","w");
            u64 key=live_legacy_pso_key();
            if(fp && (previous!=key || dest!=target || n_tri<=6)){
                fprintf(fp,"f%u %016llx %u verts -> %u:%08x/%ux%u fmt=%x mrt=%u z=%08x:%u ",
                    g_ld_frames,(unsigned long long)key,n_tri,target,g.surfaces[target].offset,
                    sf.clip_w,sf.clip_h,sf.color_format,n_mrt,sf.zeta_offset,current_zslot);
                for(u32 u=0;u<SRV_TABLE_SIZE;u++){
                    rsx_dsp_texture t;rsx_dsp_get_texture(&g.rsx,u,&t);
                    if(!t.enabled)continue;
                    fprintf(fp,"t%u=%08x/%ux%u/%02x/%08x/%08x/%u ",u,t.offset,t.width,t.height,
                        t.format,t.remap,t.wrap,slots[u]);
                }
                fprintf(fp,"\n");
                if(n_tri<=6 && g.fp_constants.count){
                    fprintf(fp,"  fc");
                    for(u32 k=0;k<g.fp_constants.count && k<30;k++){
                        fprintf(fp," [");
                        for(u32 a=0;a<4;a++){
                            float f;memcpy(&f,&g.fp_constants.values[k][a],4);
                            fprintf(fp,"%s%.6g",a?",":"",f);
                        }
                        fprintf(fp,"]");
                    }
                    fprintf(fp,"\n");
                }
                previous=key;dest=target;
            }
        }
    }
#include "pose_trace.inc"
