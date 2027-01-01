#pragma once
// A 4096-square splash owns 64 MiB of decoded pixels. After the upload
// has copied these into the renderer's ring, releasing both title pages
// on the draw thread can take most of a frame. Only pass detached CPU
// allocations to Windows. No worker may read the cache or call D3D.
typedef struct {
    PTP_WORK work;
    PVOID volatile pixels;
} tp_art_disposal;
static tp_art_disposal tp_art_disposals[2];

static void CALLBACK tp_art_dispose(PTP_CALLBACK_INSTANCE instance,void *ctx,PTP_WORK work){
    tp_art_disposal *slot=(tp_art_disposal*)ctx;
    (void)instance;
    (void)work;
    free(slot->pixels);
    InterlockedExchangePointer(&slot->pixels,NULL);
}

// The renderer owns the work handles. An exhausted queue falls back to
// immediate release, so no more than two pages can be outstanding.
static void tp_drop_splash(void *pixels){
    if(!pixels)return;
    for(unsigned i=0;i<2;i++){
        tp_art_disposal *slot=&tp_art_disposals[i];
        if(!slot->work)slot->work=CreateThreadpoolWork(tp_art_dispose,slot,NULL);
        if(slot->work && !InterlockedCompareExchangePointer(&slot->pixels,pixels,NULL)){
            SubmitThreadpoolWork(slot->work);
            return;
        }
    }
    free(pixels);
}

static void tp_drain_splashes(void){
    for(unsigned i=0;i<2;i++){
        tp_art_disposal *slot=&tp_art_disposals[i];
        if(!slot->work)continue;
        WaitForThreadpoolWorkCallbacks(slot->work,FALSE);
        CloseThreadpoolWork(slot->work);
        slot->work=NULL;
    }
}
