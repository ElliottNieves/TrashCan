/* In the existing single-consumer FIFO walker. No ring address, current
 * view or upload data is retained after returning from this packet. */
#include "rsx_upload.h"
#include <stddef.h>
extern rsx_dispatch *tp_live_upload_target(void);
extern u32 ppu_vm_size;

static int tp_upload_config(void){
    /* Leave all individual reads visible to the diagnostic paths. */
    static const char *const debug[]={
        "TP_LEGACY_RSX_UPLOAD","TP_DRAW_REFERENCE","RSX_TRACE","RSX_CONST_LOG",
        "TCONST_FIFO","TCONST_DBG","LOAD_DBG","SEQ_DBG","RSX_VERTEX_STATE_TRACE",
        "GCM_SUBCH7","GCM_OBJDBG","GCM_SUBCH_GATE","GCM_WORD_STATS","GCM_VAL_WATCH",
        "GCM_METHOD_HIST","RSX_LIVE_FEED_DBG","PPU_RWATCH","PPU_FORCE_READ_ADDR",
        "YDKJ_RWATCH","PPU_RVAL","PPU_HOTMAP","PPU_SPINBT","PT"
    };
    if(!getenv("TP_LIVE_ENGINE"))return 0;
    for(unsigned i=0;i<sizeof(debug)/sizeof(*debug);i++)
        if(getenv(debug[i]))return 0;
    return getenv("TP_GRID_BENCH") && !getenv("TP_INTERACTIVE") &&
           getenv("TP_UPLOAD_CHECK")?2:1;
}

/* Optional replay audit. Snapshot the same payload for both paths.
 * The real dispatcher handles the reference. These methods never touch
 * inline vertex storage. Compare everything else, including seen counts. */
static int tp_upload_checked(rsx_dispatch *r,rsx_state *s,u32 m,const u8 *src,u32 n){
    static rsx_dispatch reference;
    static rsx_state old;
    static unsigned long long bursts,words,programs,checked;
    static u32 last;
    u32 frame=cellGcm_flip_request_count();
    if(frame-last>=120){
        fprintf(stderr,"[tp-uploads] flip=%u bursts=%llu program=%llu words=%llu checked=%llu\n",
                frame,bursts,programs,words,checked);
        last=frame;
    }
    const int check=bursts<256 || !(bursts&511u);
    u8 sample[33*4];
    if(check){
        memcpy(sample,src,n*4);
        src=sample;
        memcpy(&reference,r,offsetof(rsx_dispatch,inline_data));
        if(s)memcpy(&old,s,sizeof old);
    }
    if(!tp_upload_packet(r,s,m,src,n))return 0;
    bursts++;words+=n;programs+=m<0x1efc;
    if(check){
        for(u32 i=0;i<n;i++){
            u32 v;memcpy(&v,sample+4*i,4);
            v=__builtin_bswap32(v);
            rsx_dispatch_method(&reference,m+i*4,v);
            if(s)rsx_process_method(&old,m+i*4,v);
        }
        if(memcmp(&reference,r,offsetof(rsx_dispatch,inline_data)) ||
           (s && memcmp(&old,s,sizeof old))){
            fprintf(stderr,"[tp-draw-fail] upload mismatch flip=%u method=%04x count=%u\n",frame,m,n);
            abort();
        }
        checked++;
    }
    return 1;
}
