#pragma once
#include "worker_math.h"
typedef void (*tp_loop_fn)(spu_context*);
enum { TP_WORKER_KERNELS=7 };
static __declspec(thread) int tp_loop_mode=-1;
static inline int tp_use_transform(void) {
    static __declspec(thread) int enabled=-1;
    if(enabled<0)enabled=getenv("TP_LEGACY_STAGE_TRANSFORM")==NULL;
    return enabled;
}
static __declspec(thread) unsigned tp_loop_period;
static __declspec(thread) int tp_loop_capture;
static __declspec(thread) const char* tp_loop_directory;
/* Bench-only inputs for isolated, local-store-only kernels. Claim one input
 * per loop in each half-window across all SPU worker threads. No guest
 * pointers, memory outside LS, save data or thread context are serialized. */
static __declspec(noinline) void tp_capture_loop(const spu_context *ctx,
        unsigned index,unsigned pc) {
    extern unsigned cellGcm_flip_request_count(void);
    extern unsigned tp_work_read(unsigned,unsigned*);
    static unsigned claimed[6][TP_WORKER_KERNELS][2];
    unsigned r=cellGcm_flip_request_count();
    unsigned window=r>=7000?2:r>=6200?1:0;
    unsigned base=window==2?7000:window==1?6200:5500;
    if(tp_loop_directory){
        unsigned slot=tp_work_read(r,&base);
        if(!slot || slot>6)return;
        window=slot-1;
    }
    if(r-base>=8 || index>=TP_WORKER_KERNELS)return;
    unsigned part=(r-base)/4;
    unsigned *slot=&claimed[window][index][part];
    if(__atomic_load_n(slot,__ATOMIC_RELAXED) ||
       __atomic_exchange_n(slot,1,__ATOMIC_RELAXED))return;
    unsigned csr=_mm_getcsr();
    const uint32_t header[8]={0x54504c31u,r,index,pc,csr,
                              sizeof(ctx->gpr),SPU_LS_SIZE,0};
    char path[180];
    int len=snprintf(path,sizeof(path),"%s/tp-loop-%u-%04x-%u.bin",
                     tp_loop_directory?tp_loop_directory:".",base,pc,part);
    if(len<0 || (size_t)len>=sizeof(path))return;
    FILE *f=fopen(path,"wb");
    int ok=f && fwrite(header,sizeof(header),1,f)==1 &&
                fwrite(ctx->gpr,sizeof(ctx->gpr),1,f)==1 &&
                fwrite(ctx->ls,SPU_LS_SIZE,1,f)==1;
    if(f && fclose(f))ok=0;
    fprintf(stderr,"[tp-loop-capture] request=%u pc=%04x sample=%u ok=%d\n",
            r,pc,part,ok);
    _mm_setcsr(csr);
}
static __declspec(noinline) void tp_check_loop(spu_context *ctx,unsigned index,
        unsigned pc,tp_loop_fn control,tp_loop_fn fast) {
    extern void *tp_scratch(unsigned);
    spu_context *ref=(spu_context*)tp_scratch(1);
    if(!ref){fprintf(stderr,"[grid] mismatch reference allocation failed\n");control(ctx);return;}
    static __declspec(thread) unsigned passed[TP_WORKER_KERNELS];
    memcpy(ref->gpr,ctx->gpr,sizeof(ref->gpr));
    ref->ls=ref->ls_store;
    memcpy(ref->ls,ctx->ls,SPU_LS_SIZE);
    control(ref);
    unsigned saved=_mm_getcsr();
    fast(ctx);
    if(saved!=_mm_getcsr() || memcmp(ref->gpr,ctx->gpr,sizeof(ref->gpr)) ||
            memcmp(ref->ls,ctx->ls,SPU_LS_SIZE)) {
        fprintf(stderr,"[grid] mismatch 664d80 loop=%x\n",pc);
        memcpy(ctx->gpr,ref->gpr,sizeof(ref->gpr));
        memcpy(ctx->ls,ref->ls,SPU_LS_SIZE);
        _mm_setcsr(saved);
        tp_loop_mode=0;
        return;
    }
    unsigned n=++passed[index];
    if(!(n&(n-1)))
        fprintf(stderr,"[worker-compare] loop=%x full_matches=%u per thread\n",pc,n);
}
static inline void tp_worker_loop(spu_context *ctx,unsigned index,unsigned pc,
        tp_loop_fn control,tp_loop_fn fast) {
    static __declspec(thread) unsigned count[TP_WORKER_KERNELS];
    if(tp_loop_mode<0) {
        const char *interval=getenv("TP_COMPARE_LISTS");
        tp_loop_period=interval?(unsigned)atoi(interval):0;
        tp_loop_mode=!getenv("TP_WORKER_REFERENCE");
        const char *capture=getenv("TP_CAPTURE_LOOPS");
        tp_loop_directory=getenv("TP_WORK_DIR");
        tp_loop_capture=tp_loop_directory || (capture && !strcmp(capture,"1") && getenv("TP_GRID_BENCH"));
    }
    if(tp_loop_capture)tp_capture_loop(ctx,index,pc);
    if(!tp_loop_mode || g_spu_ls_rdiag || g_spu_ls_wdiag)control(ctx);
    else if(tp_loop_period && count[index]++%tp_loop_period==0)
        tp_check_loop(ctx,index,pc,control,fast);
    else fast(ctx);
}
