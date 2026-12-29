/* Called after the real point expansion but before overwriting its history.
 * Only the dedicated replay build can write these proof records. Unused
 * groups are omitted unless their previous history had active slots. */
{
    static int tp_hkp_enabled=-1;
    static u32 tp_hkp_first,tp_hkp_last,tp_hkp_more,tp_hkp_end,tp_hkp_count;
    static FILE *tp_hkp_file;
    if(tp_hkp_enabled<0){
        const char *opt=getenv("TP_TRACE_FLICKER");
        int nr=opt?sscanf(opt,"%u-%u,%u-%u",&tp_hkp_first,&tp_hkp_last,&tp_hkp_more,&tp_hkp_end):0;
        tp_hkp_enabled=opt && getenv("TP_GRID_BENCH") && !getenv("TP_INTERACTIVE") &&
            (nr==2 || (nr==4 && tp_hkp_more>tp_hkp_last && tp_hkp_end>=tp_hkp_more &&
                tp_hkp_end-tp_hkp_more<512)) && tp_hkp_first &&
            tp_hkp_last>=tp_hkp_first && tp_hkp_last-tp_hkp_first<512;
    }
    if(tp_hkp_enabled){
        u32 request=cellGcm_flip_request_count();
        if(request>(tp_hkp_more?tp_hkp_end:tp_hkp_last) || tp_hkp_count>=8192){
            if(tp_hkp_file)fclose(tp_hkp_file);
            tp_hkp_file=NULL;
            tp_hkp_enabled=0;
            fprintf(stderr,"[tp-flicker-points] rows=%u capped=%d\n",tp_hkp_count,tp_hkp_count>=8192);
        }else if((request>=tp_hkp_first && request<=tp_hkp_last) || (tp_hkp_more && request>=tp_hkp_more)){
            unsigned active=0,old_active=0;
            for(unsigned j=0;j<256;j++){
                float y;
                memcpy(&y,(const u8*)dc.compact_verts+j*16+4,sizeof(y));
                active+=y>-9999.f;
                if(prev)old_active+=prev->positions[j].p[1]>-9999.f;
            }
            if(active || old_active || n){
                if(!tp_hkp_file)tp_hkp_file=fopen("flicker-points.bin","wb");
                struct {
                    u32 hdr[16];
                    float scale[2],view[16],old[16],display[16];
                    tp_water_point now[256],prior[256];
                } record={{0x484b5031u,g_ld_frames,request,(u32)tp_drop_group,
                            tp_drop_epoch,h?h->request:0,prev!=NULL,(u32)oil,
                            n,moves,(u32)tp_point_camera_changed,(u32)ccw,active,old_active,
                            dst.color_offset[0],dst.zeta_offset},{pv.scale[0],pv.scale[1]}};
                _Static_assert(sizeof(record)==8456,"flicker points layout");
                memcpy(record.now,dc.compact_verts,sizeof(record.now));
                memcpy(record.view,matrix,64);
                memcpy(record.display,tp_point_camera_changed?tp_point_camera:matrix,64);
                if(prev){
                    memcpy(record.prior,prev->positions,sizeof(record.prior));
                    memcpy(record.old,prev->matrix,64);
                }
                if(!tp_hkp_file || fwrite(&record,sizeof(record),1,tp_hkp_file)!=1){
                    if(tp_hkp_file)fclose(tp_hkp_file);
                    fprintf(stderr,"[tp-flicker-points] write failed\n");
                    tp_hkp_file=NULL;
                    tp_hkp_enabled=0;
                }else ++tp_hkp_count;
            }
        }
    }
}
