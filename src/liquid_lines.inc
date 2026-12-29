/* Staging only. The ordinary ring upload, PSO, scene depth, colour writes,
 * attachment lifetimes and both pose submissions remain in the renderer. */
static tp_kinshi_vertex tp_kinshi_vertices[TP_KINSHI_CAP];
static tp_kinshi_vertex tp_kinshi_mid[TP_KINSHI_REFS];
int tp_kinshi_moving=0, tp_kinshi_reverse=0;
u32 tp_kinshi_count=0,tp_kinshi_width=0;
if(prim==2 && dc.n_source_refs==TP_KINSHI_REFS && dc.n_verts==TP_KINSHI_REFS &&
   !dc.refs_remapped && !dc.n_cuts && ld_vertex_compact_payload() && dc.compact_verts &&
   used_layout.stride==sizeof(tp_kinshi_vertex) && used_layout.count==2 &&
   used_layout.slot_by_attr[0]==0 && used_layout.slot_by_attr[3]==1){
    static int enabled=-1;
    if(enabled<0){
        const char *s=getenv("TP_KINSHI_LINES");
        enabled=!s || strcmp(s,"0")!=0;
    }
    if(enabled && rsx_dsp_shader_control(&g.rsx)==0x02008440 &&
       rsx_dsp_reg(&g.rsx,0x1ff4)==0x25 &&
       live_legacy_pso_key()==UINT64_C(0x8a6bed5a7beb63b5)){
        rsx_dsp_surface dst;
        rsx_dsp_get_surface(&g.rsx,&dst);
        if(dst.color_offset[0]==0x06839000 && dst.zeta_offset==0x06a59000){
            static unsigned groups,rejected,active,dormant;
            ++groups;
            tp_kinshi_group *group=NULL;
            if(tp_pose_on && !tp_identity){
                static unsigned serial,ordinal;
                static tp_kinshi_group history[TP_KINSHI_GROUPS];
                if(serial!=g_ld_frames){serial=g_ld_frames;ordinal=0;}
                if(ordinal<TP_KINSHI_GROUPS)group=history+ordinal++;
            }
            // Preserve the capture path and the original ordinal even
            // when all 128 slots are deliberately disabled by the game.
            if(tp_water_trace.mode!=2 && tp_kinshi_dormant(dc.compact_verts)){
                if(group)group->frame=0;
                ++dormant;
                ++g_ld_stats.groups_empty;
                return;
            }
            rsx_dsp_viewport view;
            render_state_t state;
            rsx_dsp_get_viewport(&g.rsx,&view);
            decode_render_state(&state);
            const u32 width=g.rsx.seen[0x3b8>>2] ? rsx_dsp_reg(&g.rsx,0x3b8) : 8;
            const int reverse=state.cull_enable &&
                ((state.cull_face==0x0405 && state.front_face!=0x0901) ||
                 (state.cull_face==0x0404 && state.front_face==0x0901));
            if(!active && !rejected && groups==dormant+1)fprintf(stderr,"[tp-kinshi] first=%u width=%u smooth=%u viewport=%.2f,%.2f depth=%u,%u,%x cull=%u,%x,%x\n",
                g_ld_frames,width,rsx_dsp_reg(&g.rsx,0x3bc),view.scale[0],view.scale[1],
                state.depth_test,state.depth_write,state.depth_func,state.cull_enable,state.cull_face,state.front_face);
            int n=tp_kinshi_expand(dc.compact_verts,(const u8*)g.rsx.constants+4096,
                                   view.scale[0],view.scale[1],width,reverse,tp_kinshi_vertices);
            if(group){
                if(n<=0)group->frame=0;
                else{
                    tp_kinshi_moving=tp_kinshi_update(group,g_ld_frames,cellGcm_flip_request_count(),
                                                     dc.compact_verts,tp_kinshi_mid);
                    tp_kinshi_width=width;
                    tp_kinshi_reverse=reverse;
                }
            }
            if(n){
                static unsigned captured;
                static int trace=-1;
                if(trace<0){const char *s=getenv("TP_KINSHI_QUERY");trace=s && !strcmp(s,"1");}
                unsigned sample=n<0 ? 2 : 1;
                if(trace && !(captured&sample)){
                    int burn=0;
                    for(int j=0;j<n;j++)if(tp_kinshi_vertices[j].rgba[1]>0){burn=1;break;}
                    if(n<0 || burn){
                        captured|=sample;
                        const char *name=n<0?"kinshi-reject.bin":"kinshi-burn.bin";
                        FILE *dump=fopen(name,"wb");
                        if(dump){
                            const u32 hdr[12]={0x7beb63b5,0x8a6bed5a,2,0,256,32,9,
                                rsx_dsp_shader_control(&g.rsx),rsx_dsp_reg(&g.rsx,0x1ee0),
                                rsx_dsp_reg(&g.rsx,0x1ee4),rsx_dsp_reg(&g.rsx,0x1ee8),rsx_dsp_reg(&g.rsx,0x1ff4)};
                            fwrite(hdr,sizeof(hdr),1,dump);
                            fwrite(g.rsx.constants,sizeof(g.rsx.constants),1,dump);
                            fwrite(dc.compact_verts,32,256,dump);
                            fclose(dump);
                            fprintf(stderr,"[tp-kinshi] frame=%u capture=%s\n",g_ld_frames,name);
                        }
                    }
                }
            }
            if(n<0){
                if(!rejected++)fprintf(stderr,"[tp-kinshi] geometry rejected frame=%u width=%u\n",g_ld_frames,width);
            }else if(n>0){
                // Preserve the optional original capture before selecting
                // a host representation. Leave the guest stream unchanged.
                #include "water_points.inc"
                tp_kinshi_count=(u32)n;
                prim=PRIM_TRIANGLES;
                ++active;
                if(!(active&(active-1)))fprintf(stderr,"[tp-kinshi] frame=%u active=%u groups=%u rejected=%u segments=%u dormant=%u\n",
                    g_ld_frames,active,groups,rejected,tp_kinshi_count/6,dormant);
            }
        }
    }
}
