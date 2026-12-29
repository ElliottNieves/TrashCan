#pragma once
/* Only included in the standalone --ack build. Use the normal path for
 * every nonempty mask, including masks with no currently pending bits.
 * A peer may be setting one of those bits at this instant. In particular
 * LR production and acknowledgement must serialize on the lock-line lock.
 *
 * For exactly zero, clearing v is an atomic AND with all ones for every
 * possible event_status, and (v & 2) cannot request list-stall re-arm.
 * Retain SPU_EVENT_CLEAR itself, including its interlocked ordering. This
 * removes global lock contention on an empty ack only. It never bypasses
 * the mask read, a reservation, a DMA, or a pending event. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static __declspec(thread) int tp_ack_mode=-1;
typedef struct {unsigned long long n,zero,lr,list;} tp_ack_counts;
static __declspec(thread) tp_ack_counts tp_ack_stats[2];
static __declspec(thread) unsigned tp_ack_reported;
static volatile LONG tp_ack_active[2];

static __declspec(noinline) void tp_ack_observe(unsigned image,unsigned mask){
    tp_ack_counts *c=tp_ack_stats+(image==298404646u);
    c->zero+=mask==0;
    c->lr+=(mask&0x400u)!=0;
    c->list+=(mask&2u)!=0;
    ++c->n;
    if(!(c->n&(c->n-1)))
        fprintf(stderr,"[tp-havok-ack] tid=%lu image=%u n=%llu zero=%llu lr=%llu list=%llu\n",
                GetCurrentThreadId(),image,c->n,c->zero,c->lr,c->list);
}
static inline int tp_ack_empty(spu_context *ctx,uint32_t v){
    unsigned image=ctx->image_id;
    if(image!=281619384u && image!=298404646u)return 0;
    if(tp_ack_mode<0){
        const char *value=getenv("TP_HAVOK_ACK");
        const char *bench=getenv("TP_GRID_BENCH"),*replay=getenv("TP_REPLAY_PAD");
        tp_ack_mode=0;
        if(value && bench && !strcmp(bench,"1") && replay && !strcmp(replay,"1") && !getenv("TP_INTERACTIVE"))
            tp_ack_mode=!strcmp(value,"1") ? 1 : !strcmp(value,"2") ? 2 : 0;
    }
    if(tp_ack_mode==2)tp_ack_observe(image,v);
    if(tp_ack_mode!=1 || v)return 0;
    unsigned index=image==298404646u;
    if(!(tp_ack_reported&(1u<<index))){
        tp_ack_reported|=1u<<index;
        if(!InterlockedCompareExchange(&tp_ack_active[index],1,0))
            fprintf(stderr,"[tp-havok-ack] enabled empty mask for image=%u\n",image);
    }
    SPU_EVENT_CLEAR(ctx,0u);
    return 1;
}
