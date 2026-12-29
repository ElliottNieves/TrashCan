#pragma once
// Diagnostic, compiled only into the isolated channel variant.
#include "havok_ack.h"
#include <intrin.h>

typedef struct {
    unsigned long long polls, eligible, woke, pauses;
} hk_sync_stats;
static __declspec(thread) hk_sync_stats hk_sync_counts[2];
static __declspec(thread) int hk_sync_limit=-1, hk_sync_trace;
static volatile LONG hk_sync_seen[2];

static void hk_sync_init(void){
    const char *n=getenv("TP_HK_SYNC"), *trace=getenv("TP_HK_SYNC_TRACE");
    const char *bench=getenv("TP_GRID_BENCH"), *pad=getenv("TP_REPLAY_PAD");
    hk_sync_limit=hk_sync_trace=0;
    if(!bench || strcmp(bench,"1") || !pad || strcmp(pad,"1") || getenv("TP_INTERACTIVE"))return;
    if(n && !strcmp(n,"8"))hk_sync_limit=8;
    if(n && !strcmp(n,"32"))hk_sync_limit=32;
    if(n && !strcmp(n,"128"))hk_sync_limit=128;
    hk_sync_trace=trace && !strcmp(trace,"1");
}

static __declspec(noinline) void hk_sync_count(unsigned index,unsigned used,int eligible,int woke){
    hk_sync_stats *c=hk_sync_counts+index;
    c->pauses+=used;
    c->eligible+=eligible;
    c->woke+=woke;
    ++c->polls;
    if(!(c->polls & (c->polls-1)))
        fprintf(stderr,"[tp-hk-poll] tid=%lu image=%u cap=%d polls=%llu eligible=%llu woke=%llu pauses=%llu\n",
                GetCurrentThreadId(),index?298404646u:281619384u,hk_sync_limit,
                c->polls,c->eligible,c->woke,c->pauses);
}

// The context belongs to the running task. A coherent peer may mark its
// reservation invalid and set LR while this thread runs. Both snapshots
// are hints only. They never decide what a guest channel read returns.
static inline int hk_sync_pending(const spu_context *ctx){
    return __atomic_load_n(&ctx->resv_valid,__ATOMIC_RELAXED)!=0 &&
           !(__atomic_load_n(&ctx->event_status,__ATOMIC_RELAXED)&0x400u);
}

// Called only AFTER release of the common lock. A zero event read at
// one of the four retry sites causes another GETLLAR, including when
// the peer has not yet written. PAUSE bounds pressure on that line.
// Keep every original operation, including the zero interlocked clear.
// No sleep, wait registration, new event edge, or dependence on a peer
// wakeup. A missed hint merely costs up to the remaining PAUSE count.
static inline void hk_sync_after(spu_context *ctx,unsigned mask){
    if(mask || ctx->event_mask!=0x400u)return;
    unsigned image=ctx->image_id;
    if(image!=281619384u && image!=298404646u)return;
    if(hk_sync_limit<0)hk_sync_init();
    unsigned limit=(unsigned)hk_sync_limit;
    if(!limit && !hk_sync_trace)return;
    unsigned index=image==298404646u;
    if(!__atomic_load_n(hk_sync_seen+index,__ATOMIC_RELAXED) &&
            !InterlockedCompareExchange(hk_sync_seen+index,1,0))
        fprintf(stderr,"[tp-hk-sync] image=%u cap=%u trace=%d ack=%d\n",
                image,limit,hk_sync_trace,tp_ack_mode);
    int eligible=ctx->resv_ea!=0 && hk_sync_pending(ctx);
    unsigned used=0;
    int woke=0;
    if(eligible){
        while(used<limit){
            _mm_pause();
            ++used;
#ifdef TP_HK_SYNC_FIXTURE
            hk_sync_interleave(ctx,used);
#endif
            if(!hk_sync_pending(ctx)){woke=1;break;}
        }
    }
    if(hk_sync_trace)hk_sync_count(index,used,eligible,woke);
}
