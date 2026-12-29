#pragma once
// The owner has returned from spu_run_with_halt. A prepared, unpublished
// worker slot cannot be reserved by a peer. Only the lock-protected reserve
// path inserts a holder, and only unregister clears coh_listed. The live
// count is maintained by the context owner even when a notify breaks the
// reservation. Keep the original unregister whenever there was a holder.
static __declspec(thread) int tp_hk_release_mode=-1;
static __declspec(thread) unsigned tp_hk_release_seen,tp_hk_release_empty;
static inline int tp_hk_setup_unregister(spu_context *ctx,int prepared){
    if(prepared<0)return 1;
    if(tp_hk_release_mode<0){
        const char *s=getenv("TP_SETUP_UNREGISTER");
        tp_hk_release_mode=s && !strcmp(s,"1")?1:s && !strcmp(s,"2")?2:0;
    }
    if(!tp_hk_release_mode)return 1;
    int required=__atomic_load_n(&ctx->coh_listed,__ATOMIC_RELAXED)
        || ctx->coh_live_counted
        || __atomic_load_n(&ctx->resv_valid,__ATOMIC_RELAXED);
    if(tp_hk_release_mode==2){
        ++tp_hk_release_seen;
        tp_hk_release_empty+=!required;
        if(!(tp_hk_release_seen & (tp_hk_release_seen-1)))
            fprintf(stderr,"[tp-unregister] tid=%lu prepared=%u empty=%u\n",
                    GetCurrentThreadId(),tp_hk_release_seen,tp_hk_release_empty);
        return 1; // observation only
    }
    return required;
}
