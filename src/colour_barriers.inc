/* Preserve the sequence emitted by the two colour-input loops. Each
 * transition of an original is followed by its twin, if it has one.
 * No barrier moves across a draw, clear, depth operation or fence. */
#ifdef TP_MIRRORS
#define TP_COLOUR_BANKS tp_banks
static ID3D12Resource *tp_colour_copy(ID3D12Resource *resource,unsigned bank){
    tp_pose_pair *pair=*tp_pose_find(resource);
    return pair ? pair->twin[bank-1] : NULL;
}
#else
#define TP_COLOUR_BANKS 2u
#define tp_colour_copy(resource,bank) tp_twin(resource)
#endif
#include "frame_rate.h"
static int tp_batch_colours;
static unsigned long long tp_colour_omitted_calls;

static void tp_emit_colour_barriers(ID3D12GraphicsCommandList *list,
            const u32 *slots,u32 count,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
    D3D12_RESOURCE_BARRIER barriers[TP_VIEW_LIMIT*SRV_TABLE_SIZE];
    D3D12_RESOURCE_BARRIER t={0};
    t.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    t.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    t.Transition.StateBefore=before;
    t.Transition.StateAfter=after;
    unsigned n=0;
    for(u32 k=0;k<count;k++){
        ID3D12Resource *original=g.surfaces[slots[k]].tex;
        // A batched transition must observe the same resolved colour as
        // the single-resource path. The preceding read set has drained.
        if(tp_samples && before==D3D12_RESOURCE_STATE_RENDER_TARGET)
            tp_ms_read(list,original);
        t.Transition.pResource=original;
        barriers[n++]=t;
        for(unsigned bank=1;bank<TP_COLOUR_BANKS;bank++){
            ID3D12Resource *twin=tp_colour_copy(original,bank);
            if(!twin)continue;
            t.Transition.pResource=twin;
            barriers[n++]=t;
        }
    }
    if(n){
        list->lpVtbl->ResourceBarrier(list,n,barriers);
        tp_colour_omitted_calls+=n-1;
    }
}
