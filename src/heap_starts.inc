// Cache only the address of the first entry. Descriptors themselves are
// mutable and continue to be copied, advanced and retired by the renderer.
typedef struct {
    ID3D12DescriptorHeap *cpu_owner,*gpu_owner;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu;
    D3D12_GPU_DESCRIPTOR_HANDLE gpu;
} tp_heap_start;
static struct {
    tp_heap_start rtv,dsv,srv,srv_cpu,smp,smp_cpu;
    int enabled,check;
} tp_heaps;

static inline void tp_heap_cpu(tp_heap_start *base,ID3D12DescriptorHeap *heap,
                               D3D12_CPU_DESCRIPTOR_HANDLE *result){
    if(tp_heaps.enabled && base->cpu_owner==heap && !tp_heaps.check){
        *result=base->cpu;
        return;
    }
    heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(heap,result);
    if(!tp_heaps.enabled)return;
    if(base->cpu_owner==heap && base->cpu.ptr!=result->ptr){
        fprintf(stderr,"[tp-draw-fail] CPU descriptor heap changed frame=%u\n",g_ld_frames);
        tp_heaps.enabled=0;
    }
    base->cpu_owner=heap;
    base->cpu=*result;
}

static inline void tp_heap_gpu(tp_heap_start *base,ID3D12DescriptorHeap *heap,
                               D3D12_GPU_DESCRIPTOR_HANDLE *result){
    if(tp_heaps.enabled && base->gpu_owner==heap && !tp_heaps.check){
        *result=base->gpu;
        return;
    }
    heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(heap,result);
    if(!tp_heaps.enabled)return;
    if(base->gpu_owner==heap && base->gpu.ptr!=result->ptr){
        fprintf(stderr,"[tp-draw-fail] GPU descriptor heap changed frame=%u\n",g_ld_frames);
        tp_heaps.enabled=0;
    }
    base->gpu_owner=heap;
    base->gpu=*result;
}
