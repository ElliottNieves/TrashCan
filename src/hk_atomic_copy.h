#pragma once
#include <intrin.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "spu_context.h"

/* Windows x64, clang-cl. The original two memcpy operations can compile
 * to two independent reads of guest memory. A peer can change that line
 * between them. Force eight unaligned volatile loads, then use the same
 * eight registers for both destinations. This does NOT claim a 128-byte
 * atomic hardware load. The existing publication fence, LR invalidation,
 * lock path, comparison and retry rules still protect concurrent writes. */
#if !defined(__clang__) || !defined(_M_X64)
#error Review the GETLLAR load and barrier code for this compiler and architecture
#endif
_Static_assert(MFC_ATOMIC_LINE==128 && sizeof(((spu_context*)0)->resv_line)==128,
               "Review atomic transfer length");
static volatile long hk_atomic_mode=-1;
static volatile long hk_atomic_wait_started;
static inline __attribute__((always_inline)) int hk_atomic_private(const spu_context *ctx)
{
    return ctx->ls==ctx->ls_store && (ctx->image_id==281619384 || ctx->image_id==298404646);
}
static inline __attribute__((always_inline)) int hk_atomic_enabled(const spu_context *ctx)
{
    if(!hk_atomic_private(ctx))return 0;
    long mode=__atomic_load_n(&hk_atomic_mode,__ATOMIC_RELAXED);
    if(mode<0){
        const char *s=getenv("TP_HK_ATOMIC");
        mode=s && *s && !s[1] && *s>='1' && *s<='3'?*s-'0':0;
        const long previous=_InterlockedCompareExchange(&hk_atomic_mode,mode,-1);
        if(previous!=-1)mode=previous;
    }
    return mode&1;
}

/* The runtime has just one place to park on a channel condition variable.
 * Arm the original wake path permanently BEFORE its final predicate checks.
 * The writer already issued _InterlockedOr(event_status, SPU_EVENT_LR),
 * then cleared resv_valid. If it sees zero here, that interlocked OR was
 * ordered before the waiter's first interlocked exchange. A later check
 * therefore observes LR before parking. If exchange won, the normal
 * lock/wake runs, including during the waiter's check-to-sleep interval.
 * No per-context table, teardown race, check of a Windows CV's internals,
 * or assumption that raw SPUs cannot force channel blocking in the future.
 * This is exclusively the LR path. Other producers still use spu_ch_wake. */
static inline __attribute__((always_inline)) void hk_atomic_arm_wait(void){
    if(!__atomic_load_n(&hk_atomic_wait_started,__ATOMIC_ACQUIRE))
        _InterlockedExchange(&hk_atomic_wait_started,1);
}
/* A Havok batch can have more runnable SPUs than logical processors.
 * Once a guest has repeatedly polled the same unchanged reservation, let
 * another thread run. The writer clears resv_valid before this wake. The
 * check in WaitOnAddress closes the check-to-sleep race. One millisecond
 * timeout also covers untracked writers and guest changes without a wake.
 * Never use the wake or timeout to complete a guest operation. */
#pragma comment(lib,"synchronization.lib")
static volatile long hk_parked;
int hk_retry_small_host(void){
    const char *flag=getenv("TP_HK_PARK");
    if(flag && (*flag=='1' || *flag=='0') && !flag[1])return *flag=='1';
    DWORD_PTR process,system;
    if(GetActiveProcessorGroupCount()!=1 ||
       !GetProcessAffinityMask(GetCurrentProcess(),&process,&system) || !process)return 0;
    unsigned n=0;
    for(;process;process&=process-1)++n;
    return n<=6;
}
// Called only after a failed guest ticket comparison, outside the line
// lock. LR may already be latched from an older read. The current
// reservation is the only useful sleep predicate, and waking never grants
// the ticket. The guest must issue a fresh GETLLAR and check the owner.
void hk_ticket_wait(spu_context *ctx){
    static __declspec(thread) int enabled=-1;
    if(enabled<0){
        const char *opt=getenv("TP_HK_TICKET");
        enabled=hk_retry_small_host() && !(opt && !strcmp(opt,"0")) &&
                !getenv("SPU_LOCKSTEP") && !getenv("SPU_CHHIST");
    }
    if(!enabled || !__atomic_load_n(&ctx->resv_valid,__ATOMIC_ACQUIRE))return;
    int valid=1;
    _InterlockedIncrement(&hk_parked);
    WaitOnAddress(&ctx->resv_valid,&valid,sizeof(valid),1);
    _InterlockedDecrement(&hk_parked);
}
void hk_retry_park(spu_context *ctx){
    int valid=1;
    _InterlockedIncrement(&hk_parked);
    if(!(__atomic_load_n(&ctx->event_status,__ATOMIC_ACQUIRE)&0x400u))
        WaitOnAddress(&ctx->resv_valid,&valid,sizeof(valid),1);
    _InterlockedDecrement(&hk_parked);
}
void hk_atomic_line_wake(spu_context *ctx){
    if(__atomic_load_n(&hk_parked,__ATOMIC_ACQUIRE))
        WakeByAddressSingle((PVOID)&ctx->resv_valid);
    const long mode=__atomic_load_n(&hk_atomic_mode,__ATOMIC_RELAXED);
    if(mode>=2 && !__atomic_load_n(&hk_atomic_wait_started,__ATOMIC_ACQUIRE) &&
       hk_atomic_private(ctx)) return;
    spu_ch_wake(ctx);
}

static inline __attribute__((always_inline)) void hk_atomic_copy(uint8_t *ls,uint8_t *snapshot,const uint8_t *guest)
{
    const volatile __m128i_u *line=(const volatile __m128i_u*)guest;
    const __m128i v0=line[0], v1=line[1], v2=line[2], v3=line[3];
    const __m128i v4=line[4], v5=line[5], v6=line[6], v7=line[7];
    _ReadWriteBarrier();
#define HK_ATOMIC_STORE(p,i) _mm_storeu_si128((__m128i_u*)((p)+16*(i)),v##i)
    HK_ATOMIC_STORE(ls,0); HK_ATOMIC_STORE(ls,1);
    HK_ATOMIC_STORE(ls,2); HK_ATOMIC_STORE(ls,3);
    HK_ATOMIC_STORE(ls,4); HK_ATOMIC_STORE(ls,5);
    HK_ATOMIC_STORE(ls,6); HK_ATOMIC_STORE(ls,7);
    _ReadWriteBarrier();
#ifdef HK_ATOMIC_TEST_AFTER_LS
    HK_ATOMIC_TEST_AFTER_LS();
#endif
    HK_ATOMIC_STORE(snapshot,0); HK_ATOMIC_STORE(snapshot,1);
    HK_ATOMIC_STORE(snapshot,2); HK_ATOMIC_STORE(snapshot,3);
    HK_ATOMIC_STORE(snapshot,4); HK_ATOMIC_STORE(snapshot,5);
    HK_ATOMIC_STORE(snapshot,6); HK_ATOMIC_STORE(snapshot,7);
#undef HK_ATOMIC_STORE
    _ReadWriteBarrier();
}
