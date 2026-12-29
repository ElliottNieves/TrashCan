/* Optional sample counts on the original scene only. Resolve on the same
 * direct list and consume only after the renderer's normal fence wait. */
static struct {
    ID3D12QueryHeap *heap;
    ID3D12Resource *readback;
    unsigned checked, pending, frame, lines;
} tp_kinshi_query;
static void tp_kinshi_close(void){
    if(tp_kinshi_query.heap)tp_kinshi_query.heap->lpVtbl->Release(tp_kinshi_query.heap);
    if(tp_kinshi_query.readback)tp_kinshi_query.readback->lpVtbl->Release(tp_kinshi_query.readback);
    memset(&tp_kinshi_query,0,sizeof(tp_kinshi_query));
}
static int tp_kinshi_begin(void){
    if(!tp_kinshi_query.checked){
        tp_kinshi_query.checked=1;
        const char *s=getenv("TP_KINSHI_QUERY");
        if(!s || strcmp(s,"1"))return 0;
        D3D12_QUERY_HEAP_DESC q={0};q.Type=D3D12_QUERY_HEAP_TYPE_OCCLUSION;q.Count=32;
        D3D12_HEAP_PROPERTIES hp={0};hp.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC d={0};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width=32*8;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(FAILED(g.dev->lpVtbl->CreateQueryHeap(g.dev,&q,&IID_ID3D12QueryHeap,(void**)&tp_kinshi_query.heap)) ||
           FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&hp,D3D12_HEAP_FLAG_NONE,
              &d,D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&tp_kinshi_query.readback))){
            fprintf(stderr,"[tp-kinshi] query unavailable\n");
            return 0;
        }
    }
    if(!tp_kinshi_query.readback || tp_kinshi_query.pending>=32)return 0;
    g.list->lpVtbl->BeginQuery(g.list,tp_kinshi_query.heap,D3D12_QUERY_TYPE_OCCLUSION,tp_kinshi_query.pending);
    return 1;
}
static void tp_kinshi_end(unsigned lines,unsigned frame){
    unsigned k=tp_kinshi_query.pending++;
    g.list->lpVtbl->EndQuery(g.list,tp_kinshi_query.heap,D3D12_QUERY_TYPE_OCCLUSION,k);
    g.list->lpVtbl->ResolveQueryData(g.list,tp_kinshi_query.heap,D3D12_QUERY_TYPE_OCCLUSION,
                                   k,1,tp_kinshi_query.readback,8*k);
    tp_kinshi_query.frame=frame;
    tp_kinshi_query.lines+=lines;
}
static void tp_kinshi_finish(void){
    u64 *p=NULL;
    if(SUCCEEDED(tp_kinshi_query.readback->lpVtbl->Map(tp_kinshi_query.readback,0,NULL,(void**)&p))){
        u64 total=0;
        for(unsigned i=0;i<tp_kinshi_query.pending;i++)total+=p[i];
        tp_kinshi_query.readback->lpVtbl->Unmap(tp_kinshi_query.readback,0,NULL);
        fprintf(stderr,"[tp-kinshi-query] frame=%u groups=%u segments=%u samples=%llu\n",
            tp_kinshi_query.frame,tp_kinshi_query.pending,tp_kinshi_query.lines,(unsigned long long)total);
    }
    tp_kinshi_query.pending=tp_kinshi_query.lines=0;
}
