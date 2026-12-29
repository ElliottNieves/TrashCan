/* Use the exact wave and camera bound for each of the two images. Never
 * read the write-combined upload heap or hold a profile across scenes. */
#include "hk_waterline.h"
static int hk_line_enabled,hk_line_draw;
static u32 hk_line_frame;
static hk_waterline hk_line_view[2];
static tp_water_vertex hk_line_scratch[TP_WATER_TOP_N];
static void hk_line_start(void){
    hk_line_enabled=hk_line_draw=0;
    hk_line_frame=~0u;
    const char *v=getenv("TP_WATERLINE");
    if(!v || strcmp(v,"1") || !hk_edge_origin || getenv("TP_COMPARE_WATER") ||
       !tp_pose_on || tp_identity)return;
    char line[HK_EDGE_CAPACITY];
    int n=hk_waterline_source(line,sizeof(line),hk_edge_text);
    if(n && hk_edge_warm(line,n)){
        memcpy(hk_edge_text,line,n+1);
        hk_line_enabled=1;
    }
    fprintf(stderr,"[tp-waterline] compiled=%d\n",hk_line_enabled);
}

static void hk_line_capture(const void *current,const void *middle,
                            const float *camera,const float *half,u32 frame){
    hk_waterline src={0},dst={0};
    int full=hk_water_project_line(&src,current,camera,tp_scale);
    int mid=hk_water_project_line(&dst,middle,half,tp_scale);
    if(!full && !mid)return;
    hk_line_view[0]=src;
    hk_line_view[1]=dst;
    if(tp_screen.active)for(unsigned j=0;j<2;j++){
        hk_waterline *line=&hk_line_view[j];
        if(!line->fade)continue;
        const float cx=480.f*line->scale,cy=270.f*line->scale;
        line->x=cx+(line->x-cx)*tp_screen.x;
        line->step/=tp_screen.x;
        for(int i=0;i<16;i++)line->y[i]=cy+(line->y[i]-cy)*tp_screen.y;
    }
    hk_line_frame=frame;
    if(hk_drops_trace && !(frame%60))fprintf(stderr,
        "[tp-waterline] frame=%u real=%.3f y=%.2f secondary=%.3f y=%.2f\n",
        frame,src.fade,src.y[8],dst.fade,dst.y[8]);
}

static void hk_line_upload(u8 *destination,u32 slots,u32 bytes){
    if(!hk_line_draw || slots!=26 || bytes<512)return;
    memset(destination+432,0,80);
    if(hk_line_draw==1 && hk_line_frame==g_ld_frames)memcpy(destination+432,hk_line_view,80);
}
