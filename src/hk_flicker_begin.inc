/* Replay-only diagnostic. Include inside the secondary draw immediately
 * after the submitted m[] is copied. The matching end must follow all
 * pose, overlay and fluid overrides. No reads from WC GPU uploads. */
static int tp_hkf_enabled=-1;
static u32 tp_hkf_first,tp_hkf_last,tp_hkf_more,tp_hkf_end,tp_hkf_previous,tp_hkf_request;
static FILE *tp_hkf_capture,*tp_hkf_mesh;
if(tp_hkf_enabled<0){
    const char *opt=getenv("TP_TRACE_FLICKER");
    int nr=opt?sscanf(opt,"%u-%u,%u-%u",&tp_hkf_first,&tp_hkf_last,&tp_hkf_more,&tp_hkf_end):0;
    tp_hkf_enabled=tp_pose_log && opt && !getenv("TP_INTERACTIVE") &&
        (nr==2 || (nr==4 && tp_hkf_more>tp_hkf_last && tp_hkf_end>=tp_hkf_more &&
            tp_hkf_end-tp_hkf_more<512)) &&
        tp_hkf_first && tp_hkf_last>=tp_hkf_first && tp_hkf_last-tp_hkf_first<512;
}
if(tp_hkf_enabled && tp_hkf_previous!=g_ld_frames){
    tp_hkf_previous=g_ld_frames;
    tp_hkf_request=cellGcm_flip_request_count();
    if(tp_hkf_request>(tp_hkf_more?tp_hkf_end:tp_hkf_last)){
        if(tp_hkf_capture)fclose(tp_hkf_capture);
        if(tp_hkf_mesh)fclose(tp_hkf_mesh);
        tp_hkf_capture=tp_hkf_mesh=NULL;
        tp_hkf_enabled=0;
    }else if(tp_hkf_request>=tp_hkf_first && !tp_hkf_capture){
        tp_hkf_capture=fopen("flicker.bin","wb");
        if(!tp_hkf_capture)tp_hkf_enabled=0;
        else{
            tp_hkf_mesh=fopen("flicker-mesh.bin","wb");
            fprintf(stderr,"[tp-flicker] capture=%u-%u second=%u-%u mesh=%d\n",
                tp_hkf_first,tp_hkf_last,tp_hkf_more,tp_hkf_end,tp_hkf_mesh!=NULL);
        }
    }
}
FILE *tp_hkf_file=tp_hkf_request<=tp_hkf_last || (tp_hkf_more && tp_hkf_request>=tp_hkf_more)
    ?tp_hkf_capture:NULL;
const u32 tp_hkf_count=tp_history[tp_history_index].count,tp_hkf_vb=tp_pose_vb;
float tp_hkf_view[16];
const u64 tp_hkf_fp=packet?packet->fp:0;
u32 tp_hkf_uploads=0;
#define tp_cb_upload(dest,pipe,transform,src) do { \
    tp_cb_upload(dest,pipe,transform,src); \
    if(tp_hkf_file){memcpy(tp_hkf_view,(src),64);++tp_hkf_uploads;} \
} while(0)
