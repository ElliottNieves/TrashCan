#pragma once
/* Included by hk_stat_variant.py in the title's generated channel copy.
 * A completed line command has already published its actual result in
 * ctx->atomic_stat. MFC_RdAtomicStat has no FIFO, clear or wait semantics.
 * Do not predict GETLLAR success or interpret individual status bits. */
static SPU_TLS int hk_stat_mode=-1;
static SPU_TLS int hk_stat_cache;
static SPU_TLS unsigned long long hk_stat_checks,hk_stat_misses;

static __declspec(noinline) void hk_stat_start(void)
{
    const char *mode=getenv("TP_HK_STAT");
    const char *bench=getenv("TP_GRID_BENCH"),*replay=getenv("TP_REPLAY_PAD");
    hk_stat_mode=0;
    if(!mode)mode=getenv("TP_HK_GET");
    if(!mode || getenv("SPU_CHHIST") ||
       getenv("SPU_POLLTRACE") || getenv("SPU_PCSAMPLE") ||
       getenv("SPU_LOCKSTEP"))return;
    if(!strcmp(mode,"1"))hk_stat_mode=1;
    else if(!strcmp(mode,"2") && bench && !strcmp(bench,"1") &&
            replay && !strcmp(replay,"1") && !getenv("TP_INTERACTIVE"))hk_stat_mode=2;
    if(!hk_stat_mode)return;
    /* mfc_for consults a process-static option. Do not initialize or
       enable the registry cache on behalf of a caller. A non-null recent
       pointer alone is not evidence of an engine still owned by ctx. */
    const char *cache=getenv("SPU_MFC_LOOKUP_CACHE");
    hk_stat_cache=cache && !strcmp(cache,"1");
}

static inline __attribute__((always_inline)) int hk_stat_owner(spu_context *ctx)
{
    /* Preserve the nestable private engine override and the exact acquire
       order in mfc_for. A stale TLS pointer is never dereferenced. First
       access, saturation and any invalidation re-enter the real registry. */
    if(ctx==tp_active_grid_ctx)return tp_active_grid_engine!=NULL;
    if(!hk_stat_cache)return 0;
    uint64_t generation=atomic_load_explicit(&s_mfc_cache_generation,memory_order_acquire);
    return generation!=UINT64_MAX && generation==s_mfc_recent.generation &&
           ctx==s_mfc_recent.ctx && s_mfc_recent.engine!=NULL;
}

static inline __attribute__((always_inline)) int hk_stat_try(spu_context *ctx)
{
    extern __declspec(thread) LONGLONG tp_job_begin;
    if((ctx->image_id!=281619384 && ctx->image_id!=298404646) ||
       ctx->ls!=ctx->ls_store || tp_job_begin)return 0;
    if(__builtin_expect(hk_stat_mode<0,0))hk_stat_start();
    if(!hk_stat_mode)return 0;
    if(__builtin_expect(!hk_stat_owner(ctx),0)){
        if(hk_stat_mode==2)++hk_stat_misses;
        return 0;
    }
    return hk_stat_mode;
}

/* Validation alone executes the complete original mfc_for and read.
 * Both paths must return the identical 16 bytes including unused lanes.
 * Keep the exact stop check outside this function and before both paths. */
static __declspec(noinline) u128 hk_stat_check(spu_context *ctx,u128 candidate)
{
    u128 reference=spu_make_preferred_u32(mfc_channel_read(mfc_for(ctx),ctx,MFC_RdAtomicStat));
    if(memcmp(&candidate,&reference,sizeof(reference))){
        fprintf(stderr,"[tp-hk-stat] mismatch image=%d pc=%x candidate=%u ref=%u\n",
                ctx->image_id,ctx->pc,candidate._u32[0],reference._u32[0]);
        abort();
    }
    unsigned long long n=++hk_stat_checks;
    if(!(n&(n-1)))
        fprintf(stderr,"[tp-hk-stat] image=%d checked=%llu registry_fallback=%llu\n",
                ctx->image_id,n,hk_stat_misses);
    return reference;
}
