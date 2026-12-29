#pragma once
/* Only included inside the checked local tp_dma.h, immediately after its
 * original mfc_do_transfer, now called hk_get_reference. No change to the
 * submit, watchdog, list, stall, exception or completion paths. */
_Static_assert(MFC_GET_CMD==0x40 && MFC_GETB_CMD==0x41 && MFC_GETF_CMD==0x42 &&
               SPU_LS_SIZE==0x40000 && MFC_MAX_DMA_SIZE==0x4000 &&
               SPU_THREAD_EA_BASE==0xf0000000u,"Review Havok DMA limits");

/* Like the runtime's own diagnostic gates, options are set before launch.
 * Any configured watch, even one set to zero, selects the reference path.
 * Maintain the complete list of environment keys in the checked DMA header,
 * including options outside the transfer itself. */
static const char *const hk_get_diagnostics[]={
    "LBP_SKIP_NULL_DMA","PS3RECOMP_SPU_PUT_WATCH","SPU_CMDDUMP","SPU_CMDHIST",
    "SPU_DMACHK","SPU_DMATRACE","SPU_DMATRACE_ALL","SPU_DMATRACE_RAW",
    "SPU_DMA_LAX","SPU_DMA_RANGE","SPU_DMA_REPEAT_BACKOFF_MS","SPU_DMA_REPEAT_LIMIT",
    "SPU_DMA_REPEAT_LOG","SPU_DMA_REPEAT_SECS","SPU_DMA_SKIP_DUMP","SPU_DMA_WATCH",
    "SPU_DSP_IMAGE_EA","SPU_DUMP_GET","SPU_GETHIST","SPU_H2LSRC","SPU_LS_WATCH",
    "SPU_MFC_TRACE","SPU_OVL_DIAG","SPU_POISON_DMA_WATCH","SPU_PUTEA","SPU_PUTHIST",
    "SPU_ROWCOV","SPU_SMC_HI","SPU_SMC_LO","SPU_SMC_WATCH","SPU_STACKEA_WATCH",
    "SPU_TAGPROBE","SPU_VRAMPC","SPU_WATCHEA","SPU_WATCHEA_EVERY","SPU_WATCHLSA",
    "YDKJ_CRI_CHAIN","YDKJ_DMA_IMG","YDKJ_NO_CRI_R4"
};
static int hk_get_state=-1;
static SPU_THREAD_LOCAL unsigned long long hk_get_hits[2];
static __declspec(noinline) void hk_get_observe(unsigned image)
{
    const unsigned index=image==298404646u;
    const unsigned long long n=++hk_get_hits[index];
    if(n && !(n&(n-1)))
        fprintf(stderr,"[tp-hk-get] worker=%s thread=%lu would_use=%llu reference=1\n",
                index?"integrate":"collide",(unsigned long)GetCurrentThreadId(),n);
}
static __declspec(noinline) int hk_get_start(void)
{
    const char *s=getenv("TP_HK_GET");
    int active=!s?0:!strcmp(s,"1")?1:!strcmp(s,"2")?2:0;
    for(unsigned i=0;active && i<sizeof(hk_get_diagnostics)/sizeof(hk_get_diagnostics[0]);++i)
        if(getenv(hk_get_diagnostics[i]))active=0;
    __atomic_store_n(&hk_get_state,active,__ATOMIC_RELAXED);
    return active;
}

static inline int hk_get_eligible(const spu_context *spu,uint32_t lsa,uint64_t ea,
                                  uint32_t size,uint32_t cmd)
{
#if defined(SPU_DMA_LOG)
    return 0;
#else
    if(cmd-MFC_GET_CMD>2u || (spu->image_id!=281619384 && spu->image_id!=298404646) ||
       spu->ls!=spu->ls_store)return 0;
    int active=__atomic_load_n(&hk_get_state,__ATOMIC_RELAXED);
    if(active<0)active=hk_get_start();
    if(!active)return 0;
    /* Narrower than legal DMA. Defer short/unaligned, wrapped LSAs,
     * alternate address spaces, peer stores and the 368-byte GET that
     * sets s_desc_ea to the complete original path. */
    extern uint32_t g_barrier_sync_watch;
    if((size-16u)>(MFC_MAX_DMA_SIZE-16u) || ((size|lsa|(uint32_t)ea)&15u) ||
       size==368u || lsa>SPU_LS_SIZE-size || ea<0x10000u || ea>=SPU_THREAD_EA_BASE ||
       !vm_base || tp_water_current || g_spu_ls_watch_n!=0 || g_barrier_sync_watch)
        return 0;
    /* Exactly the hot hit in mfc_ea_range_committed. Never probe an
     * unmarked page twice: the original code alone queries/commits it.
     * Single-page, EA below peer space and <=16 KiB rule out wrap. */
    extern uint8_t g_vm_page_bitmap[65536/8];
    if(((uint32_t)ea&65535u)+size>65536u)return 0;
    const uint32_t page=(uint32_t)ea>>16;
    if(!((g_vm_page_bitmap[page>>3]>>(page&7))&1))return 0;
    if(active==2){
        hk_get_observe((unsigned)spu->image_id);
        return 0;
    }
    return 1;
#endif
}

static inline int mfc_do_transfer(spu_context *spu,uint32_t lsa,uint64_t ea,
                                  uint32_t size,uint32_t cmd)
{
    if(!hk_get_eligible(spu,lsa,ea,size,cmd))
        return hk_get_reference(spu,lsa,ea,size,cmd);
    uint8_t *dest=spu->ls+lsa;
    memcpy(dest,vm_base+(uint32_t)ea,size);
    extern void spu_overlay_note_get(spu_context*,uint32_t,const uint8_t*,uint32_t);
    spu_overlay_note_get(spu,(uint32_t)ea,dest,size);
    return 0;
}
