/* Keep CPU-side geometry observations separate from timed builds. */
#include "overlay_trace.inc"
{
    static int trace_pose=-1,trace_menu,trace_penalty,trace_worker,trace_deform,trace_sign,trace_sky_sign,trace_timer;
    if(trace_pose<0){
        trace_menu=getenv("TP_TRACE_MENU")!=NULL;
        trace_penalty=getenv("TP_TRACE_PENALTY")!=NULL;
        trace_sign=trace_penalty && getenv("TP_TRACE_MESH")!=NULL;
        trace_sky_sign=trace_sign && getenv("TP_TRACE_SKY_SIGN")!=NULL;
        trace_pose=getenv("TP_POSE_TRACE")!=NULL;
        const char *timer=getenv("TP_TRACE_TIMER");
        trace_timer=trace_sign && getenv("TP_GRID_BENCH") && timer && !strcmp(timer,"1");
        trace_worker=getenv("TP_TRACE_WORKER")!=NULL;
        trace_deform=getenv("TP_TRACE_SKIN")!=NULL;
    }
    /* Optional local replay of the Stage 3 timer box. Its colour pass
     * carries world-space vertices despite the ordinary rigid shader.
     * Require a current Stage 3 depth marker and the exact material. */
    if(trace_timer && g_ld_frames>=1550){
        static FILE *timer_file;
        static u32 timer_stage_frame;
        if(g_ld_frames>4450){
            if(timer_file)fclose(timer_file);
            timer_file=NULL;trace_timer=0;
        }else if(vertex_data && uploaded_vertices && uploaded_vertices<=2048 &&
                 vertex_stride>=16 && vertex_stride<=256 &&
                 (sf.zeta_offset==0x06a59000 || sf.zeta_offset==0x08d39000 ||
                  sf.zeta_offset==0x07339000)){
            rsx_dsp_texture material;
            rsx_dsp_get_texture(&g.rsx,0,&material);
            u64 shader=g_ld_current_pso.vp_hash;
            if(sf.zeta_offset==0x08d39000 && material.offset==0x0247e100 &&
               shader==UINT64_C(0x9a132be93c06f985))timer_stage_frame=g_ld_frames;
            if(timer_stage_frame==g_ld_frames && material.offset==0x00aef500){
                if(!timer_file)timer_file=fopen("timer-mesh.bin","wb");
                u32 hdr[10]={0x54505731u,g_ld_frames,cellGcm_flip_request_count(),
                    sf.zeta_offset,material.offset,(u32)shader,(u32)(shader>>32),
                    vertex_stride,uploaded_vertices,
                    ld_vertex_compact_payload()?(u32)used_layout.slot_by_attr[8]:8};
                if(!timer_file || fwrite(hdr,sizeof(hdr),1,timer_file)!=1 ||
                   fwrite((u8*)g.rsx.constants+4096,16,12,timer_file)!=12 ||
                   fwrite(vertex_data,vertex_stride,uploaded_vertices,timer_file)!=uploaded_vertices ||
                   fflush(timer_file)){
                    if(timer_file)fclose(timer_file);
                    timer_file=NULL;trace_timer=0;
                    fprintf(stderr,"[tp-timer-trace] write failed at frame %u\n",g_ld_frames);
                }
            }
        }
    }
    if(trace_deform && g_ld_frames>=1580){
        static FILE *mesh_file;
        if(g_ld_frames>2350){
            if(mesh_file)fclose(mesh_file);
            mesh_file=NULL;trace_deform=0;
        }else if(vertex_data && uploaded_vertices && uploaded_vertices<=2048 &&
                 vertex_stride>=16 && vertex_stride<=256 &&
                 (sf.zeta_offset==0x06a59000 || sf.zeta_offset==0x08d39000 ||
                  sf.zeta_offset==0x07439000 || sf.zeta_offset==0x07339000)){
            rsx_dsp_texture mat;
            rsx_dsp_get_texture(&g.rsx,0,&mat);
            if(mat.offset==0x00c87600 || mat.offset==0x0b940000 ||
               mat.offset==0x002f4a00 || mat.offset==0x0a9ae000){
                if(!mesh_file)mesh_file=fopen("deform-mesh.bin","wb");
                u64 shader=g_ld_current_pso.vp_hash;
                u32 hdr[10]={0x54505731u,g_ld_frames,cellGcm_flip_request_count(),
                    sf.zeta_offset,mat.offset,(u32)shader,(u32)(shader>>32),
                    vertex_stride,uploaded_vertices,
                    ld_vertex_compact_payload()?(u32)used_layout.slot_by_attr[8]:8};
                if(mesh_file){
                    fwrite(hdr,sizeof(hdr),1,mesh_file);
                    fwrite((u8*)g.rsx.constants+4096,16,12,mesh_file);
                    fwrite(vertex_data,vertex_stride,uploaded_vertices,mesh_file);
                }
            }
        }
    }
    if(trace_sign && (g_ld_frames>=3280 || (g_ld_frames>=2370 && g_ld_frames<=2850))){
        static FILE *sign_file;
        static int sky_seen;
        static u32 sky_frame,sky_count,sky_material;
        if(g_ld_frames>4270){
            if(sign_file)fclose(sign_file);
            sign_file=NULL;trace_sign=0;
        }else if(vertex_data && uploaded_vertices && uploaded_vertices<=2048 &&
                 vertex_stride>=16 && vertex_stride<=256 &&
                 (sf.zeta_offset==0x06a59000 || sf.zeta_offset==0x08d39000 ||
                  sf.zeta_offset==0x07439000 || sf.zeta_offset==0x07339000)){
            rsx_dsp_texture sign;
            rsx_dsp_get_texture(&g.rsx,0,&sign);
            u64 shader=g_ld_current_pso.vp_hash;
            if(sf.zeta_offset==0x08d39000 && sign.offset==0x0a46c000 &&
               shader==UINT64_C(0x9a132be93c06f985))sky_seen=1;
            /* The route can change the printed colour material. Capture
             * candidate meshes, including culled edges. Only a colour
             * candidate on the recorded depth count may name a later
             * shadow trace. This never authorizes a pose match. */
            int variant=trace_sky_sign && sky_seen && g_ld_frames<3280 && uploaded_vertices<=128;
            if(variant && sf.zeta_offset==0x08d39000 && sign.offset==0x0002c800 &&
               shader==UINT64_C(0x9a132be93c06f985)){
                sky_frame=g_ld_frames;sky_count=uploaded_vertices;
            }
            int print=variant && sf.zeta_offset==0x06a59000 && vertex_stride==48 &&
                      shader==UINT64_C(0xdc80e67f96a16a40);
            if(print && g_ld_frames==sky_frame && uploaded_vertices==sky_count &&
               sign.offset!=0x0000c800 && sign.offset!=0x000d7400)sky_material=sign.offset;
            int selected=g_ld_frames<3280 ?
                sky_seen && (sign.offset==0x0000c800 || sign.offset==0x0002c800 ||
                 sign.offset==0x000d7400 || sign.offset==0x037ae300 ||
                 print || (variant && sky_material && sign.offset==sky_material &&
                 sf.zeta_offset==0x07339000 && shader==UINT64_C(0x9a132be93c06f985))) :
                (sign.offset==0x051cca00 || sign.offset==0x051eca00 || sign.offset==0x0520ca00 ||
                 sign.offset==0x00d14c00 || sign.offset==0x00d34c00 || sign.offset==0x00ddf800 ||
                 (shader==UINT64_C(0xdc80e67f96a16a40) && sign.offset!=0x0013e900));
            if(selected){
                if(!sign_file)sign_file=fopen("sign-mesh.bin","wb");
                u32 hdr[10]={0x54505731u,g_ld_frames,cellGcm_flip_request_count(),
                    sf.zeta_offset,sign.offset,(u32)shader,(u32)(shader>>32),
                    vertex_stride,uploaded_vertices,
                    ld_vertex_compact_payload()?(u32)used_layout.slot_by_attr[8]:8};
                /* A short replay can exit before the end of the capture
                 * window. Flush complete draws without touching normal runs. */
                if(!sign_file || fwrite(hdr,sizeof(hdr),1,sign_file)!=1 ||
                   fwrite((u8*)g.rsx.constants+4096,16,12,sign_file)!=12 ||
                   fwrite(vertex_data,vertex_stride,uploaded_vertices,sign_file)!=uploaded_vertices ||
                   fflush(sign_file)){
                    if(sign_file)fclose(sign_file);
                    sign_file=NULL;trace_sign=0;
                    fprintf(stderr,"[tp-sign-trace] write failed at frame %u\n",g_ld_frames);
                }
            }
        }
    }
    if(trace_worker && g_ld_frames>=2960 && g_ld_frames<=3180){
        static FILE *actor_file;
        u32 request=cellGcm_flip_request_count();
        /* Capture the board crossing and the seated character's entrance
         * together, including depth and shadow aliases. */
        if(request>=3050 && request<=3095 && vertex_data && uploaded_vertices &&
           uploaded_vertices<=2048 && vertex_stride>=16 && vertex_stride<=256 &&
           (sf.zeta_offset==0x06a59000 || sf.zeta_offset==0x08d39000 ||
            sf.zeta_offset==0x07439000)){
            if(!actor_file)actor_file=fopen("worker-mesh.bin","wb");
            rsx_dsp_texture material;
            rsx_dsp_get_texture(&g.rsx,0,&material);
            u64 shader=g_ld_current_pso.vp_hash;
            u32 hdr[10]={0x54505731u,g_ld_frames,request,sf.zeta_offset,material.offset,
                         (u32)shader,(u32)(shader>>32),vertex_stride,uploaded_vertices,
                         ld_vertex_compact_payload()?(u32)used_layout.slot_by_attr[8]:8};
            if(actor_file){
                fwrite(hdr,sizeof(hdr),1,actor_file);
                fwrite((u8*)g.rsx.constants+4096,16,12,actor_file);
                fwrite(vertex_data,vertex_stride,uploaded_vertices,actor_file);
            }
        }else if(actor_file && request>3095){fclose(actor_file);actor_file=NULL;}
    }
    if(trace_worker ? (g_ld_frames>=2960 && g_ld_frames<=3180) :
       trace_penalty ? ((g_ld_frames>=3300 && g_ld_frames<=4750) &&
                        (g_ld_frames%8u)<2u) :
       trace_menu ? (g_ld_frames>=700 && g_ld_frames<=1510) :
       (trace_pose && ((g_ld_frames>=1590 && g_ld_frames<=1670) ||
                       (g_ld_frames>=1770 && g_ld_frames<=1780) ||
                       (g_ld_frames>=2090 && g_ld_frames<=2100)))){
        static FILE *pose_file;
        if(!pose_file)pose_file=fopen("transforms.bin","wb");
        if(pose_file){
            rsx_dsp_vertex_attr pos;rsx_dsp_get_vertex_attr(&g.rsx,0,&pos);
            rsx_dsp_texture t;rsx_dsp_get_texture(&g.rsx,0,&t);
            u64 key=live_legacy_pso_key();
            u32 hdr[12]={g_ld_frames,cellGcm_flip_request_count(),target,sf.zeta_offset,
                n_tri,uploaded_vertices,vertex_stride,pos.offset,t.offset,
                rsx_dsp_vertex_data_base_offset(&g.rsx),(u32)key,(u32)(key>>32)};
            fwrite(hdr,sizeof(hdr),1,pose_file);
            fwrite((u8*)g.rsx.constants+4096,16,12,pose_file);
            float v[4]={0};
            if(vertex_stride>=16 && uploaded_vertices)memcpy(v,vertex_data,16);
            fwrite(v,16,1,pose_file);
        }
    }
}
