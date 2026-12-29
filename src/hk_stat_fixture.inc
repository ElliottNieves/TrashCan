/* Compiled into a private copy of the native MFC lifetime test only.
 * Includes the production registry with PAGE_NOACCESS retired owners.
 * The complete patched channel unit is also syntax-checked separately. */
#include <setjmp.h>
#define HK_REQUIRE(expr) do { if(!(expr)){ \
    fprintf(stderr,"hk_stat failure line %d: %s\n",__LINE__,#expr);abort(); \
} } while(0)

__declspec(thread) LONGLONG tp_job_begin,tp_mfc_time;
static jmp_buf hk_stop;
static void hk_stat_fixture_halt(spu_context *ctx){
    HK_REQUIRE(ctx->status==SPU_STATUS_STOPPED);
    longjmp(hk_stop,1);
}
#include "readers.inc"

static int hk_stat_expected;
static void hk_stat_values(spu_context *ctx,int expected)
{
    static const uint32_t patterns[]={4,1,0,2,4,0x80000001u,0xffffffffu};
    HK_REQUIRE(hk_stat_try(ctx)==expected);
    for(int i=0;i<7;++i){
        ctx->atomic_stat=patterns[i];
        const unsigned long long before=hk_stat_checks;
        u128 a=stat_reference(ctx,MFC_RdAtomicStat);
        u128 b=stat_trial(ctx,MFC_RdAtomicStat);
        HK_REQUIRE(!memcmp(&a,&b,sizeof(a)));
        HK_REQUIRE(b._u32[0]==patterns[i] && !b._u32[1] && !b._u32[2] && !b._u32[3]);
        HK_REQUIRE(ctx->atomic_stat==patterns[i] && hk_stat_checks==before+(expected==2));
    }
}
static void hk_stat_private(spu_context *ctx){
    HK_REQUIRE(tp_active_grid_ctx==ctx && tp_active_grid_engine!=NULL);
    hk_stat_values(ctx,hk_stat_expected);
}

static void hk_stat_stopped(spu_context *ctx)
{
    int mode=hk_stat_mode;
    unsigned long long prior=hk_stat_checks;
    ctx->stop_request=1;
    if(!setjmp(hk_stop)){
        (void)stat_trial(ctx,MFC_RdAtomicStat);
        abort();
    }
    HK_REQUIRE(hk_stat_mode==mode && hk_stat_checks==prior);
    ctx->stop_request=0;
    ctx->status=SPU_STATUS_RUNNING;
}

static void hk_stat_diagnostics(spu_context *ctx)
{
    /* Check the option gates without actually enabling tracing or
       creating a background SPU_PCSAMPLE thread. */
    static const char *const vars[]={
        "TP_INTERACTIVE","SPU_CHHIST","SPU_POLLTRACE","SPU_PCSAMPLE","SPU_LOCKSTEP"
    };
    for(unsigned i=0;i<sizeof(vars)/sizeof(vars[0]);++i){
        HK_REQUIRE(!_putenv_s(vars[i],"1"));
        hk_stat_mode=-1;
        // Interactive builds use the normal fast path. Only comparison
        // mode requires a private replay. Tracing always takes precedence.
        int expect=(i==0 && hk_stat_expected==1)?1:0;
        HK_REQUIRE(hk_stat_try(ctx)==expect && hk_stat_mode==expect);
        HK_REQUIRE(!_putenv_s(vars[i],""));
    }
    HK_REQUIRE(!_putenv_s("TP_HK_GET","1"));
    HK_REQUIRE(!_putenv_s("TP_INTERACTIVE","1"));
    HK_REQUIRE(!_putenv_s("TP_HK_STAT",""));
    hk_stat_mode=-1;
    HK_REQUIRE(hk_stat_try(ctx)==1);
    HK_REQUIRE(!_putenv_s("TP_HK_STAT","0"));
    hk_stat_mode=-1;
    HK_REQUIRE(!hk_stat_try(ctx));
    HK_REQUIRE(!_putenv_s("TP_HK_GET",""));
    HK_REQUIRE(!_putenv_s("TP_INTERACTIVE",""));
    HK_REQUIRE(!_putenv_s("TP_HK_STAT",hk_stat_expected==2?"2":hk_stat_expected?"1":"0"));
    hk_stat_mode=-1;
    HK_REQUIRE(hk_stat_try(ctx)==hk_stat_expected);
}

/* Time only established, registered status reads in the native fixture.
 * No work submission, contention or event loops. A volatile indirect
 * function pointer keeps both units callable with all channel numbers.
 * Alternate ABBA/BAAB to limit warmup and frequency effects. */
typedef u128 (*hk_stat_reader)(spu_context*,uint32_t);
static __declspec(noinline) double hk_stat_elapsed(spu_context *ctx,hk_stat_reader read)
{
    hk_stat_reader volatile entry=read;
    const unsigned n=120000;
    unsigned sum=0;
    LARGE_INTEGER a,b,hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&a);
    for(unsigned i=0;i<n;++i){
        ctx->atomic_stat=i&7;
        sum+=entry(ctx,MFC_RdAtomicStat)._u32[0];
    }
    QueryPerformanceCounter(&b);
    HK_REQUIRE(sum==(n/8u)*28u);
    return (b.QuadPart-a.QuadPart)*1e9/(n*hz.QuadPart);
}
static int hk_stat_order(const void *a,const void *b)
{
    double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
static void hk_stat_timing(spu_context *ctx)
{
    double a[11],b[11],delta[11];
    int wins=0;
    HK_REQUIRE(hk_stat_try(ctx)==1);
    (void)hk_stat_elapsed(ctx,stat_reference);
    (void)hk_stat_elapsed(ctx,stat_trial);
    for(int i=0;i<11;++i){
        a[i]=b[i]=0;
        for(int j=0;j<4;++j){
            if((j==1 || j==2)^(i&1))b[i]+=.5*hk_stat_elapsed(ctx,stat_trial);
            else a[i]+=.5*hk_stat_elapsed(ctx,stat_reference);
        }
        delta[i]=a[i]-b[i];
        wins+=delta[i]>0;
    }
    qsort(a,11,sizeof(double),hk_stat_order);
    qsort(b,11,sizeof(double),hk_stat_order);
    qsort(delta,11,sizeof(double),hk_stat_order);
    printf("STATUS ns/read reference=%.3f trial=%.3f paired_saving=%.3f wins=%d/11\n",
           a[5],b[5],delta[5],wins);
}

static void hk_stat_fixture(void)
{
    const char *v=getenv("TP_HK_STAT");
    const int mode=!v?0:!strcmp(v,"1")?1:!strcmp(v,"2")?2:0;
    hk_stat_expected=mode;
    const int registered=spu_mfc_cache_enabled()?mode:0;
    spu_context *c=calloc(2,sizeof(*c));
    HK_REQUIRE(c!=NULL && !s_mfc_slots);
    c[0].ls=c[0].ls_store; c[1].ls=c[1].ls_store;
    c[0].image_id=281619384; c[1].image_id=298404646;
    cache_fixture_lock=&s_mfc_claim_lock;
    hk_stat_stopped(c);
    HK_REQUIRE(!s_mfc_slots && hk_stat_mode==-1);
    for(unsigned i=0;i<2;++i){
        spu_context *ctx=c+i,*peer=c+1-i;
        ctx->atomic_stat=4;
        HK_REQUIRE(!hk_stat_try(ctx));
        HK_REQUIRE(stat_trial(ctx,MFC_RdAtomicStat)._u32[0]==4);
        HK_REQUIRE(s_mfc_slots && s_mfc_slots->ctx==ctx);
        mfc_engine *owner=mfc_for(ctx);
        owner->tag_completed=0xabcd;
        hk_stat_values(ctx,registered);
        if(i==0 && registered==1 && getenv("TP_HK_STAT_TIMING"))hk_stat_timing(ctx);
        hk_stat_stopped(ctx);
        int image=ctx->image_id;
        ctx->image_id=0;
        hk_stat_values(ctx,0);
        ctx->image_id=image;
        ctx->ls=peer->ls_store;
        hk_stat_values(ctx,0);
        ctx->ls=ctx->ls_store;
        tp_job_begin=1;
        hk_stat_values(ctx,0);
        tp_job_begin=0;
        ctx->list_stall_stat=0x2468;
        HK_REQUIRE(stat_trial(ctx,MFC_RdListStallStat)._u32[0]==0x2468 && !ctx->list_stall_stat);
        ctx->mfc_tag_status=0x82;
        HK_REQUIRE(stat_trial(ctx,MFC_RdTagStat)._u32[0]==0x82);
        tp_run_grid_job(hk_stat_private,ctx);
        HK_REQUIRE(!tp_active_grid_ctx && !tp_active_grid_engine);
        HK_REQUIRE(mfc_for(ctx)==owner && owner->tag_completed==0xabcd);
        (void)mfc_for(peer);
        HK_REQUIRE(!hk_stat_try(ctx));
        HK_REQUIRE(mfc_for(ctx)==owner);
        spu_mfc_release(peer);
        /* An unrelated release must invalidate the cached owner too. */
        HK_REQUIRE(!hk_stat_try(ctx));
        atomic_store(&cache_fixture_reads,0);
        (void)stat_trial(ctx,MFC_RdAtomicStat);
        HK_REQUIRE(atomic_load(&cache_fixture_reads)==1);
        hk_stat_values(ctx,registered);
        spu_mfc_release(ctx);
        HK_REQUIRE(!s_mfc_slots && !hk_stat_try(ctx));
        /* Reuse the exact address after the guarded free. */
        ctx->atomic_stat=1;
        HK_REQUIRE(stat_trial(ctx,MFC_RdAtomicStat)._u32[0]==1 && s_mfc_slots);
        HK_REQUIRE(mfc_for(ctx)->tag_completed==UINT32_MAX);
        spu_mfc_forget_range((uintptr_t)ctx,(uintptr_t)(ctx+1));
        HK_REQUIRE(!s_mfc_slots && !hk_stat_try(ctx));
    }
    tp_run_grid_job(hk_stat_diagnostics,c);
    HK_REQUIRE(!s_mfc_slots && !tp_active_grid_ctx && !tp_active_grid_engine);
    printf("PASS atomic status mode=%d cache=%d checks=%llu fallbacks=%llu\n",
           mode,spu_mfc_cache_enabled(),hk_stat_checks,hk_stat_misses);
    free(c);
}

static void hk_stat_saturated(void)
{
    HK_REQUIRE(atomic_load(&s_mfc_cache_generation)==UINT64_MAX);
    spu_context *ctx=calloc(1,sizeof(*ctx));
    HK_REQUIRE(ctx!=NULL);
    ctx->ls=ctx->ls_store;ctx->image_id=281619384;
    (void)mfc_for(ctx);
    hk_stat_values(ctx,0);
    spu_mfc_release(ctx);
    free(ctx);
}
#undef HK_REQUIRE
