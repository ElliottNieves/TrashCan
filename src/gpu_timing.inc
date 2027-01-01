/* D3D12 direct queue, read back only after the renderer's own completion
 * fence. Each submission has two queries. The calibration relates GPU ticks
 * to the host's QPC for an offline trace. Optional, benchmark only. */
extern unsigned cellGcm_flip_request_count(void);
extern const unsigned tp_detail_first;
enum { TP_MAX_LISTS=32 };
static unsigned tp_list_index,tp_chunk_draws;
static tp_chunk_plan tp_chunks;
static int tp_park_submit;
static unsigned tp_park_lists;
static struct {
    ID3D12QueryHeap *heap;
    ID3D12Resource *readback;
    UINT64 hz,ref_gpu,ref_cpu;
    LONGLONG qpc_hz;
    int enabled;
    unsigned seq;
    LONGLONG parts[6],mark;
    LONGLONG sent[TP_MAX_LISTS],returned[TP_MAX_LISTS];
    unsigned draws;
} tp_gpu;
static LONGLONG tp_clock_now(void) {
    LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart;
}
static void tp_gpu_drop(void) {
    if(tp_gpu.readback)tp_gpu.readback->lpVtbl->Release(tp_gpu.readback);
    if(tp_gpu.heap)tp_gpu.heap->lpVtbl->Release(tp_gpu.heap);
    memset(&tp_gpu,0,sizeof(tp_gpu));
}
static void tp_gpu_start(void) {
    const char *limit=getenv("TP_DRAW_CHUNK");
    tp_chunks=(tp_chunk_plan){0};
    if(limit && atoi(limit)>=32)tp_chunks.limit=(unsigned)atoi(limit);
    tp_park_submit=tp_pose_on && tp_chunks.limit==TP_CHUNK_NORMAL && getenv("TP_PARK_SUBMIT")!=NULL;
    tp_chunks.adaptive=tp_pose_on && !tp_park_submit && tp_chunks.limit==TP_CHUNK_NORMAL &&
                       getenv("TP_ADAPT_CHUNK")!=NULL;
    if(!getenv("TP_TIMELINE"))return;
    D3D12_QUERY_HEAP_DESC hd={0};
    hd.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;hd.Count=2*TP_MAX_LISTS;
    D3D12_HEAP_PROPERTIES hp={0};hp.Type=D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC bd={0};
    bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=16*TP_MAX_LISTS;
    bd.Height=bd.DepthOrArraySize=bd.MipLevels=1;
    bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    LARGE_INTEGER freq;QueryPerformanceFrequency(&freq);
    tp_gpu.qpc_hz=freq.QuadPart;
    if(FAILED(g.dev->lpVtbl->CreateQueryHeap(g.dev,&hd,&IID_ID3D12QueryHeap,(void**)&tp_gpu.heap)) ||
       FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&hp,D3D12_HEAP_FLAG_NONE,&bd,
                D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&tp_gpu.readback)) ||
       FAILED(g.queue->lpVtbl->GetTimestampFrequency(g.queue,&tp_gpu.hz)) || !tp_gpu.hz ||
       FAILED(g.queue->lpVtbl->GetClockCalibration(g.queue,&tp_gpu.ref_gpu,&tp_gpu.ref_cpu))) {
        fprintf(stderr,"[tp-trace-fail] GPU timestamps unavailable\n");
        tp_gpu_drop();return;
    }
    tp_gpu.enabled=1;
    fprintf(stderr,"[tp-clock] %lld %llu\n",tp_gpu.qpc_hz,tp_gpu.hz);
    g.list->lpVtbl->EndQuery(g.list,tp_gpu.heap,D3D12_QUERY_TYPE_TIMESTAMP,0);
}
static void tp_gpu_stop_list(void) {
    g.list->lpVtbl->EndQuery(g.list,tp_gpu.heap,D3D12_QUERY_TYPE_TIMESTAMP,2*tp_list_index+1);
    g.list->lpVtbl->ResolveQueryData(g.list,tp_gpu.heap,D3D12_QUERY_TYPE_TIMESTAMP,2*tp_list_index,2,tp_gpu.readback,16*tp_list_index);
}
static void tp_gpu_finish(unsigned reason,LONGLONG submitted,LONGLONG wait) {
    LONGLONG complete=tp_clock_now();
    D3D12_RANGE r={0,16*(tp_list_index+1)},none={0,0};
    UINT64 *stamp=NULL;
    unsigned flip=cellGcm_flip_request_count();
    if(FAILED(tp_gpu.readback->lpVtbl->Map(tp_gpu.readback,0,&r,(void**)&stamp))) {
        fprintf(stderr,"[tp-trace-fail] GPU timestamp map failed\n");return;
    }
    UINT64 stamps[2*TP_MAX_LISTS];
    memcpy(stamps,stamp,r.End);
    tp_gpu.readback->lpVtbl->Unmap(tp_gpu.readback,0,&none);
    if((++tp_gpu.seq%120)==0) {
        UINT64 gt,ct;
        if(SUCCEEDED(g.queue->lpVtbl->GetClockCalibration(g.queue,&gt,&ct))){
            tp_gpu.ref_gpu=gt;tp_gpu.ref_cpu=ct;
        }
    }
    if((flip>=1400 || flip>=tp_detail_first) && flip<=12001) {
        double scale=(double)tp_gpu.qpc_hz/tp_gpu.hz;
        for(unsigned i=0;i<=tp_list_index;i++) {
            UINT64 a=stamps[2*i],b=stamps[2*i+1];
            if(b<a || (i && a<stamps[2*i-1]))fprintf(stderr,"[tp-trace-fail] GPU timestamps out of order\n");
            LONGLONG begin=(LONGLONG)tp_gpu.ref_cpu+(LONGLONG)((LONGLONG)(a-tp_gpu.ref_gpu)*scale);
            // A prefix has a CPU submission span, no independent fence wait.
            int early=i<tp_list_index;
            fprintf(stderr,"[tp-gpu] %u %u %lld %lld %lld %lld %llu\n",flip,early?100u:reason,
                    early?tp_gpu.sent[i]:submitted,early?tp_gpu.returned[i]:wait,
                    early?tp_gpu.returned[i]:complete,begin,b-a);
        }
    }
}
// Split after the draw's final barriers. Subsequent draws already bind
// graphics state. Keep every allocation, upload, descriptor and retired
// texture alive until the existing ld_flush fence covering the entire queue.
static void tp_submit_prefix(void) {
    if(tp_gpu.enabled)tp_gpu_stop_list();
    HRESULT hr=g.list->lpVtbl->Close(g.list);
    if(SUCCEEDED(hr)){
        ID3D12CommandList *lists[]={(ID3D12CommandList*)g.list};
        if(tp_gpu.enabled)tp_gpu.sent[tp_list_index]=tp_clock_now();
        g.queue->lpVtbl->ExecuteCommandLists(g.queue,1,lists);
        if(tp_gpu.enabled)tp_gpu.returned[tp_list_index]=tp_clock_now();
        // Reset only the recording interface. Never reset the allocator here.
        hr=g.list->lpVtbl->Reset(g.list,g.alloc,NULL);
    }
    if(FAILED(hr)){
        fprintf(stderr,"[d3d-fail] partial list hr=0x%08lX frame=%u\n",(unsigned long)hr,g_ld_frames);
        g.ready=0;
        return;
    }
    const unsigned submitted=tp_chunk_draws;
    if(tp_chunks.adaptive)tp_chunks.limit=TP_CHUNK_NORMAL;
    ++tp_list_index;
    tp_chunk_draws=0;
    if(tp_gpu.enabled)g.list->lpVtbl->EndQuery(g.list,tp_gpu.heap,D3D12_QUERY_TYPE_TIMESTAMP,2*tp_list_index);
    static unsigned count;
    ++count;
    if(!(count&(count-1)))fprintf(stderr,"[tp-chunk] draws=%u submissions=%u frame=%u\n",submitted,count,g_ld_frames);
}
static void tp_submit_chunk(void) {
    if(!tp_chunks.limit || !g.ready || tp_list_index+1>=(tp_pose_on?TP_MAX_LISTS:8) ||
       ++tp_chunk_draws<tp_chunks.limit)return;
    tp_submit_prefix();
}

// On a self-jump the RSX reader has reached commands the SPU is still
// producing. Submit completed work before waiting. Preserve both banks,
// allocator, ring offsets, fence ownership and the pending guest command.
static void tp_bind_reset(void);
void tp_park_submit_ready(void) {
    if(!tp_park_submit || !g.ready || tp_chunk_draws<32 || tp_list_index>=8)return;
    tp_submit_prefix();
    tp_bind_reset();
    ++tp_park_lists;
    if(tp_gpu.enabled && !(tp_park_lists&(tp_park_lists-1)))
        fprintf(stderr,"[tp-early] parked lists=%u frame=%u\n",tp_park_lists,g_ld_frames);
}
static void tp_draw_part(unsigned i) {
    LONGLONG t=tp_clock_now();
    tp_gpu.parts[i]+=t-tp_gpu.mark;
    tp_gpu.mark=t;
}
static void tp_draw_report(LONGLONG a,LONGLONG b) {
    unsigned flip=cellGcm_flip_request_count();
    if((flip>=1400 || flip>=tp_detail_first) && flip<=12001)
        fprintf(stderr,"[tp-draw] %u %lld %lld %u %lld %lld %lld %lld %lld %lld\n",
            flip,a,b,tp_gpu.draws,tp_gpu.parts[0],tp_gpu.parts[1],tp_gpu.parts[2],
            tp_gpu.parts[3],tp_gpu.parts[4],tp_gpu.parts[5]);
    memset(tp_gpu.parts,0,sizeof(tp_gpu.parts));tp_gpu.draws=0;
}
