/* Each extra pose has independent render targets, depth, resolves and feedback.
 * Uploads and immutable textures remain shared. Commands are recorded directly
 * after their original counterparts, under the same allocator and fence.
 * No second guest callbacks, queue signals, readbacks or CPU surface writes. */
#include "srv_reuse.h"
#include "frame_rate.h"
_Static_assert(SRV_TABLE_SIZE==16,"Unexpected number of shader resources per draw");
static int tp_pose_on;
static unsigned tp_banks=1,tp_bank=1;
static float tp_ratios[TP_VIEW_LIMIT];
extern void tp_prepare_views(unsigned,float*);
// All mirror operations start and finish on the centre pose. Only the
// outer draw records history. The other poses are derived
// from the accepted display changes, never by advancing history again.
#define TP_MIRRORS for(tp_bank=1;tp_pose_on && tp_bank<tp_banks ? 1 : (tp_bank=1,0);++tp_bank)

/* The pacer holds the swap chain's direct queue. The scene can run ahead
 * only after the existing fence has finished publishing both snapshots. */
static ID3D12CommandQueue *tp_display_queue;
static void tp_display_restore(void){
    if(!tp_display_queue)return;
    g.queue->lpVtbl->Release(g.queue);
    g.queue=tp_display_queue;
    tp_display_queue=NULL;
}
typedef struct tp_pose_pair {
    ID3D12Resource *original, *twin[TP_VIEW_LIMIT-1];
    struct tp_pose_pair *next;
} tp_pose_pair;
static tp_pose_pair *tp_pose_map[256];

static tp_pose_pair **tp_pose_find(ID3D12Resource *r) {
    uintptr_t key=(uintptr_t)r;
    tp_pose_pair **p=&tp_pose_map[((key>>6) ^ (key>>14)) & 255];
    while(*p && (*p)->original!=r)p=&(*p)->next;
    return p;
}
static ID3D12Resource *tp_twin(ID3D12Resource *r) {
    tp_pose_pair *p=*tp_pose_find(r);
    return p ? p->twin[tp_bank-1] : NULL;
}
#include "scene_msaa.inc"
static void tp_pose_retire(ID3D12Resource *r) {
    /* Called at the original resource's fence, including after a resize. */
    tp_pose_pair **link=tp_pose_find(r), *p=*link;
    if(!p)return;
    *link=p->next;
    for(unsigned j=0;j<TP_VIEW_LIMIT-1;j++)if(p->twin[j])p->twin[j]->lpVtbl->Release(p->twin[j]);
    free(p);
}
#include "title_targets.inc"
static void tp_pose_drop(void) {
    tp_title_clear();
    tp_bank=1;
    for(unsigned i=0;i<256;i++)
        while(tp_pose_map[i])tp_pose_retire(tp_pose_map[i]->original);
    tp_pose_on=0;
}
static HRESULT tp_pose_resource(ID3D12Device *dev, const D3D12_HEAP_PROPERTIES *heap,
        D3D12_HEAP_FLAGS flags, const D3D12_RESOURCE_DESC *desc, D3D12_RESOURCE_STATES state,
        const D3D12_CLEAR_VALUE *clear, REFIID iid, void **out) {
    HRESULT hr=tp_title_create(dev,heap,flags,desc,state,clear,iid,out);
    if(!tp_pose_on || FAILED(hr))return hr;
    tp_pose_pair *p=(tp_pose_pair*)calloc(1,sizeof(*p));
    HRESULT extra=p?S_OK:E_OUTOFMEMORY;
    for(unsigned j=0;j+1<tp_banks && SUCCEEDED(extra);j++)
        extra=tp_title_create(dev,heap,flags,desc,state,clear,iid,(void**)&p->twin[j]);
    if(FAILED(extra)){
        fprintf(stderr,"[tp-pose-bank] allocation failed %08lx %llux%u fmt=%u, disabling second render\n",
                (unsigned long)extra,(unsigned long long)desc->Width,desc->Height,(unsigned)desc->Format);
        if(p)for(unsigned j=0;j<TP_VIEW_LIMIT-1;j++)if(p->twin[j])p->twin[j]->lpVtbl->Release(p->twin[j]);
        free(p);
        tp_pose_on=0;
        return hr;
    }
    p->original=(ID3D12Resource*)*out;
    *tp_pose_find(p->original)=p;
    return hr;
}

/* Every shader-visible table and CPU SRV/UAV descriptor has a counterpart
 * at the same index in each bank. Samplers use the original heap. */
static D3D12_CPU_DESCRIPTOR_HANDLE tp_twin_rtv(D3D12_CPU_DESCRIPTOR_HANDLE h) {
    h.ptr+=tp_bank*(size_t)(LD_SWAP_BUFFERS+MAX_SURFACES)*g.rtv_step;
    return h;
}
static D3D12_CPU_DESCRIPTOR_HANDLE tp_twin_dsv(D3D12_CPU_DESCRIPTOR_HANDLE h) {
    h.ptr+=tp_bank*(size_t)(1+MAX_SURFACES)*g.dsv_step;
    return h;
}
static D3D12_CPU_DESCRIPTOR_HANDLE tp_pose_cpu(D3D12_CPU_DESCRIPTOR_HANDLE h) {
    h.ptr+=tp_bank*(size_t)SRV_CPU_HEAP_SLOTS*g.srv_step;
    return h;
}
static D3D12_CPU_DESCRIPTOR_HANDLE tp_pose_dst(D3D12_CPU_DESCRIPTOR_HANDLE h) {
    h.ptr+=tp_bank*(size_t)SRV_RING_TABLES*SRV_TABLE_SIZE*g.srv_step;
    return h;
}
static D3D12_GPU_DESCRIPTOR_HANDLE tp_twin_table(D3D12_GPU_DESCRIPTOR_HANDLE h) {
    h.ptr+=tp_bank*(u64)SRV_RING_TABLES*SRV_TABLE_SIZE*g.srv_step;
    return h;
}
static void tp_pose_srv(ID3D12Device *dev,ID3D12Resource *r,
        const D3D12_SHADER_RESOURCE_VIEW_DESC *sd,D3D12_CPU_DESCRIPTOR_HANDLE h) {
    tp_invalidate_tables();
    dev->lpVtbl->CreateShaderResourceView(dev,r,sd,h);
    TP_MIRRORS{
        ID3D12Resource *other=tp_twin(r);
        dev->lpVtbl->CreateShaderResourceView(dev,other?other:r,sd,tp_pose_cpu(h));
    }
}
static void tp_pose_uav(ID3D12Device *dev,ID3D12Resource *r,ID3D12Resource *counter,
        const D3D12_UNORDERED_ACCESS_VIEW_DESC *ud,D3D12_CPU_DESCRIPTOR_HANDLE h) {
    tp_invalidate_tables();
    dev->lpVtbl->CreateUnorderedAccessView(dev,r,counter,ud,h);
    TP_MIRRORS
        dev->lpVtbl->CreateUnorderedAccessView(dev,tp_twin(r),counter,ud,tp_pose_cpu(h));
}
static void tp_pose_rtv(ID3D12Device *dev,ID3D12Resource *r,
        const D3D12_RENDER_TARGET_VIEW_DESC *rd,D3D12_CPU_DESCRIPTOR_HANDLE h) {
    dev->lpVtbl->CreateRenderTargetView(dev,r,rd,h);
    TP_MIRRORS
        dev->lpVtbl->CreateRenderTargetView(dev,tp_twin(r),rd,tp_twin_rtv(h));
}
static void tp_pose_dsv(ID3D12Device *dev,ID3D12Resource *r,
        const D3D12_DEPTH_STENCIL_VIEW_DESC *dd,D3D12_CPU_DESCRIPTOR_HANDLE h) {
    dev->lpVtbl->CreateDepthStencilView(dev,r,dd,h);
    TP_MIRRORS
        dev->lpVtbl->CreateDepthStencilView(dev,tp_twin(r),dd,tp_twin_dsv(h));
}
static void tp_pose_barrier(ID3D12GraphicsCommandList *list,UINT n,const D3D12_RESOURCE_BARRIER *b) {
    if(tp_samples)for(UINT i=0;i<n;i++)
        if(b[i].Type==D3D12_RESOURCE_BARRIER_TYPE_TRANSITION &&
           b[i].Transition.StateBefore==D3D12_RESOURCE_STATE_RENDER_TARGET)
            tp_ms_read(list,b[i].Transition.pResource);
    list->lpVtbl->ResourceBarrier(list,n,b);
    TP_MIRRORS {
    D3D12_RESOURCE_BARRIER mirrors[4];
    UINT count=0;
    for(UINT i=0;i<n;i++){
        D3D12_RESOURCE_BARRIER m=b[i];
        ID3D12Resource **p;
        if(m.Type==D3D12_RESOURCE_BARRIER_TYPE_TRANSITION)p=&m.Transition.pResource;
        else if(m.Type==D3D12_RESOURCE_BARRIER_TYPE_UAV)p=&m.UAV.pResource;
        else continue;
        *p=tp_twin(*p);
        if(!*p)continue;
        mirrors[count++]=m;
        if(count==4){list->lpVtbl->ResourceBarrier(list,count,mirrors);count=0;}
    }
    if(count)list->lpVtbl->ResourceBarrier(list,count,mirrors);
    }
}
#include "colour_barriers.inc"
static void tp_pose_copy_region(ID3D12GraphicsCommandList *list,
        const D3D12_TEXTURE_COPY_LOCATION *dst,UINT x,UINT y,UINT z,
        const D3D12_TEXTURE_COPY_LOCATION *src,const D3D12_BOX *box) {
    list->lpVtbl->CopyTextureRegion(list,dst,x,y,z,src,box);
    TP_MIRRORS {
    D3D12_TEXTURE_COPY_LOCATION d=*dst,s=*src;
    d.pResource=tp_twin(d.pResource);
    if(!d.pResource)continue;
    s.pResource=tp_twin(s.pResource);
    list->lpVtbl->CopyTextureRegion(list,&d,x,y,z,s.pResource?&s:src,box);
    }
}
static void tp_pose_clear_color(ID3D12GraphicsCommandList *list,D3D12_CPU_DESCRIPTOR_HANDLE h,
        const FLOAT rgba[4],UINT n,const D3D12_RECT *rects) {
    if(tp_samples && tp_scene_rtv.ptr==h.ptr && !n)tp_ms_color_clear();
    list->lpVtbl->ClearRenderTargetView(list,h,rgba,n,rects);
    TP_MIRRORS list->lpVtbl->ClearRenderTargetView(list,tp_twin_rtv(h),rgba,n,rects);
}
static void tp_pose_clear_depth(ID3D12GraphicsCommandList *list,D3D12_CPU_DESCRIPTOR_HANDLE h,
        D3D12_CLEAR_FLAGS flags,FLOAT depth,UINT8 stencil,UINT n,const D3D12_RECT *rects) {
    if(tp_samples && tp_scene_dsv.ptr==h.ptr && !n)tp_ms_depth_clear(list,flags,depth,stencil);
    list->lpVtbl->ClearDepthStencilView(list,h,flags,depth,stencil,n,rects);
    TP_MIRRORS list->lpVtbl->ClearDepthStencilView(list,tp_twin_dsv(h),flags,depth,stencil,n,rects);
}
