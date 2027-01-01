#pragma once
#include <intrin.h>
#include <stdlib.h>
#include <string.h>

static __declspec(thread) int hk_empty_mode=-1;
/* A zero event acknowledgement in these two tasks can be followed by
 * the same GETLLAR/read/ack loop thousands of times. Back off only after
 * repeated empty reads on one line, outside every guest lock. The values
 * below are scheduling hints only. Leave every read, acknowledgement,
 * reservation, retry, and subsequent peer event to the original code. */
static __declspec(thread) int hk_retry_mode,hk_retry_fixed;
static __declspec(thread) unsigned hk_retry_streak,hk_retry_line;
static __declspec(thread) int hk_can_park;
#ifndef HK_RETRY_YIELD
int hk_retry_small_host(void);
void hk_retry_park(spu_context *ctx);
void hk_ticket_wait(spu_context *ctx);
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall SwitchToThread(void);
#endif
#define HK_RETRY_YIELD() ((void)SwitchToThread())
#else
// Standalone instruction tests replace host scheduling with counters.
#define hk_retry_small_host() 0
#define hk_retry_park(ctx) HK_RETRY_YIELD()
#define hk_ticket_wait(ctx) HK_RETRY_YIELD()
#endif
// A long poll loop can monopolise the shared reservation lock. Increase
// spacing only for repeated empty reads at one address. Check for the
// peer after every PAUSE, even at the longest interval.
#ifndef HK_RETRY_PAUSE
#define HK_RETRY_PAUSE() _mm_pause()
#endif
static inline __attribute__((always_inline)) void hk_after_empty(spu_context *ctx){
    if(!hk_retry_mode)return;
    uint32_t line=__atomic_load_n(&ctx->resv_ea,__ATOMIC_RELAXED);
    if(ctx->event_mask!=0x400u || !line ||
       !__atomic_load_n(&ctx->resv_valid,__ATOMIC_RELAXED) ||
       (__atomic_load_n(&ctx->event_status,__ATOMIC_RELAXED)&0x400u)){
        hk_retry_streak=0;return;
    }
    if(hk_retry_line!=line){hk_retry_line=line;hk_retry_streak=0;}
    unsigned step=++hk_retry_streak;
    if(step<32)return;
    if(!(step&63u)){
        if(hk_can_park)hk_retry_park(ctx);
        else HK_RETRY_YIELD();
        return;
    }
    const unsigned budget=hk_retry_fixed || step<128 ? 8 : step<512 ? 16 : 32;
    for(unsigned n=0;n<budget;n++){
        HK_RETRY_PAUSE();
        if(!__atomic_load_n(&ctx->resv_valid,__ATOMIC_RELAXED) ||
           (__atomic_load_n(&ctx->event_status,__ATOMIC_RELAXED)&0x400u))break;
    }
}
static __declspec(noinline) void hk_retry_init(void){
    const char *e=getenv("TP_HK_ZERO_ACK"),*retry=getenv("TP_HK_RETRY");
    hk_empty_mode=e && !strcmp(e,"1") && !getenv("SPU_CHHIST") && !getenv("SPU_LOCKSTEP");
    hk_retry_mode=hk_empty_mode && retry && !strcmp(retry,"1");
    const char *fixed=getenv("TP_HK_RETRY_FIXED");
    hk_retry_fixed=fixed && !strcmp(fixed,"1");
    hk_can_park=hk_retry_mode && !hk_retry_fixed && hk_retry_small_host();
    hk_retry_streak=hk_retry_line=0;
}
// Only used by the reviewed WrEventAck sites. An empty mask still does
// the same full interlocked operation, with no list rearm or LR bit cleared.
// All nonzero writes go through the complete locked channel handler.
static inline __attribute__((always_inline)) void hk_ack(spu_context *ctx,u128 value){
    if(__builtin_expect(hk_empty_mode<0,0))hk_retry_init();
#ifdef HK_EASTERN_TASK
    const int reviewed=ctx->image_id==447044336u || ctx->image_id==408817562u;
#else
    const int reviewed=ctx->image_id==281619384u || ctx->image_id==298404646u;
#endif
    if(hk_empty_mode && !value._u32[0] && reviewed){
        SPU_EVENT_CLEAR(ctx,0u);
        hk_after_empty(ctx);
        return;
    }
    hk_retry_streak=0;
    spu_wrch(ctx,SPU_WrEventAck,value);
}
