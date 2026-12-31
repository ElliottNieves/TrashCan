// Optional coverage pass for the main scene. The normal draws still produce
// the exact depth, stencil, shadow and readback resources used by the port.
// Seed colour from the composed background and resolve only the colour
// attachment, before any of its consumers. No multisampled swap buffers.
#include "pso_limits.h"
extern "C" HRESULT tp_ms_create_pipeline(ID3D12Device*,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,
                                         ID3D12PipelineState**);
struct SceneSamples {
    unsigned samples=0,count=0,prepared=0;
    bool cleanDepth=false,needsSeed=true,dirty=false,disabled=false,enabled=true;
    float depth=1;
    unsigned char stencil=0;
    DisplayFilter seed;
    struct Attachment {
        ComPtr<Tex> color,z,source;
        ComPtr<ID3D12DescriptorHeap> input,rtv,dsv;
        D3D12_CPU_DESCRIPTOR_HANDLE colorView{},depthView{};
    } view[TP_VIEW_LIMIT];
    struct Variant {
        ID3D12PipelineState *base=nullptr;
        ComPtr<ID3D12PipelineState> ms;
        DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
    } variants[8192],warm[TP_PSO_WARM_CAPACITY];
    unsigned warmed=0;
    ID3D12PipelineState *pass=nullptr;
    DXGI_FORMAT fmt=DXGI_FORMAT_UNKNOWN;
    bool supported(ID3D12Device *dev,DXGI_FORMAT format){
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q{};
        q.Format=format;q.SampleCount=samples;
        return SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,&q,sizeof q)) &&
               q.NumQualityLevels>0;
    }
    // All banks are distinct textures. Build the transitions once when the
    // attachments are made, then submit each phase as a single barrier batch.
    using Barrier=D3D12_RESOURCE_BARRIER;
    Barrier resolveIn[TP_VIEW_LIMIT*2]{},resolveOut[TP_VIEW_LIMIT*2]{};
    Barrier seedIn[TP_VIEW_LIMIT]{},seedOut[TP_VIEW_LIMIT]{};
    static Barrier barrier(Tex *tex,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to){
        Barrier b{};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={tex,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,from,to};
        return b;
    }
    // Only before the first MSAA command. No descriptors or textures
    // from a failed or mismatched attempt have been bound to a list.
    void discard(){
        for(auto& v:view)v={};
        seed={};
        prepared=0;
        fmt=DXGI_FORMAT_UNKNOWN;
    }
    bool prepare(ID3D12Device *dev,D3D12_RESOURCE_DESC d,unsigned n){
        if(!n || n>TP_VIEW_LIMIT)return false;
        fmt=d.Format;
        if(!supported(dev,fmt) || !supported(dev,DXGI_FORMAT_D32_FLOAT_S8X24_UINT) ||
           !seed.init(dev,nullptr,UINT(d.Width),d.Height,samples,fmt))return false;
        d.SampleDesc={samples,0};d.Alignment=0;d.MipLevels=1;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        for(unsigned j=0;j<n;j++){
            auto& v=view[j];
            D3D12_DESCRIPTOR_HEAP_DESC h{};
            h.NumDescriptors=1;h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            if(FAILED(dev->CreateDescriptorHeap(&h,IID_PPV_ARGS(&v.rtv))))return false;
            h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
            if(FAILED(dev->CreateDescriptorHeap(&h,IID_PPV_ARGS(&v.dsv))))return false;
            h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;h.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            if(FAILED(dev->CreateDescriptorHeap(&h,IID_PPV_ARGS(&v.input))))return false;
            v.colorView=v.rtv->GetCPUDescriptorHandleForHeapStart();
            v.depthView=v.dsv->GetCPUDescriptorHandleForHeapStart();
            d.Format=fmt;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,
                         nullptr,IID_PPV_ARGS(&v.color))))return false;
            d.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_DEPTH_WRITE,
                         nullptr,IID_PPV_ARGS(&v.z))))return false;
            dev->CreateRenderTargetView(v.color.Get(),nullptr,v.colorView);
            dev->CreateDepthStencilView(v.z.Get(),nullptr,v.depthView);
        }
        prepared=n;
        return true;
    }
    bool allocate(ID3D12Device *dev,Tex **base,unsigned n){
        const auto d=base[0]->GetDesc();
        const bool prebuilt=prepared && n==prepared && d.Width==seed.width &&
            d.Height==seed.height && d.Format==fmt && d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D &&
            d.DepthOrArraySize==1 && d.Layout==D3D12_TEXTURE_LAYOUT_UNKNOWN;
        if(!prebuilt){
            if(prepared)discard();
            if(!prepare(dev,d,n))return false;
        }
        for(unsigned j=0;j<n;j++){
            auto &v=view[j];
            v.source=base[j];
            dev->CreateShaderResourceView(base[j],nullptr,v.input->GetCPUDescriptorHandleForHeapStart());
            constexpr auto rt=D3D12_RESOURCE_STATE_RENDER_TARGET;
            constexpr auto src=D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
            constexpr auto dst=D3D12_RESOURCE_STATE_RESOLVE_DEST;
            constexpr auto ps=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            resolveIn[2*j]=barrier(v.color.Get(),rt,src);
            resolveIn[2*j+1]=barrier(base[j],rt,dst);
            resolveOut[2*j]=barrier(v.color.Get(),src,rt);
            resolveOut[2*j+1]=barrier(base[j],dst,rt);
            seedIn[j]=barrier(base[j],rt,ps);
            seedOut[j]=barrier(base[j],ps,rt);
        }
        count=n;
        if(prebuilt && std::getenv("TP_SHADER_TIMING"))
            std::fprintf(stderr,"[tp-msaa] reused startup attachments\n");
        std::fprintf(stderr,"[tp-msaa] scene %ux%u samples=%u banks=%u\n",seed.width,seed.height,samples,n);
        return true;
    }
    void resolve(List *list){
        if(!dirty)return;
        list->ResourceBarrier(2*count,resolveIn);
        for(unsigned j=0;j<count;j++){
            auto& v=view[j];
            list->ResolveSubresource(v.source.Get(),0,v.color.Get(),0,fmt);
        }
        list->ResourceBarrier(2*count,resolveOut);
        dirty=false;
    }
    bool seedBackground(List *list){
        struct {float fit[2],pixel[2];unsigned enabled;} settings{{1,1},{1.f/seed.width,1.f/seed.height},0};
        list->ResourceBarrier(count,seedIn);
        for(unsigned j=0;j<count;j++){
            auto& v=view[j];
            seed.triangle(list,v.input.Get(),v.colorView,&settings);
        }
        list->ResourceBarrier(count,seedOut);
        needsSeed=false;
        return true;
    }
};
static std::unique_ptr<SceneSamples> ms;
// A permanent single-sample fallback must also be visible to Settings.
// Keep the launcher's requested quality for the next launch.
static int tp_ms_disable(){
    ms->disabled=true;
    auto &live=tp_live::state();
    live.msaaFailed=true;
    int expected=live.multisample;
    if(expected)live.aa.compare_exchange_strong(expected,0);
    ++live.revision;
    return -1;
}
extern "C" int tp_ms_start(){
    auto aa=std::getenv("TP_AA");
    unsigned count=!aa?0:!_stricmp(aa,"MSAA2x")?2:!_stricmp(aa,"MSAA4x")?4:0;
    if(count){ms=std::make_unique<SceneSamples>();ms->samples=count;}
    return count;
}
extern "C" void tp_ms_stop(){ms.reset();}
extern "C" void tp_ms_prepare(ID3D12Device *dev,unsigned w,unsigned h,unsigned n){
    if(!ms || ms->disabled || ms->count || ms->prepared || !output ||
       !output->memoryAdapter || std::getenv("TP_MSAA_LAZY"))return;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if(FAILED(output->memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)) ||
       info.CurrentUsage>=info.Budget ||
       !tp_rates::canStageSamples(n,w,h,ms->samples,info.Budget-info.CurrentUsage))return;
    // This is only a prediction. Bind the real scene SRVs and construct
    // transitions on the first eligible draw after checking the target.
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=w;d.Height=h;d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    LARGE_INTEGER a,b,hz;QueryPerformanceCounter(&a);
    const bool ready=ms->prepare(dev,d,n);
    if(!ready)ms->discard();
    if(std::getenv("TP_SHADER_TIMING")){
        QueryPerformanceCounter(&b);QueryPerformanceFrequency(&hz);
        std::fprintf(stderr,"[tp-msaa] startup %s banks=%u ms=%.3f\n",ready?"ready":"deferred",
                     n,1000.0*(b.QuadPart-a.QuadPart)/hz.QuadPart);
    }
}
extern "C" void tp_ms_compile(ID3D12Device *dev,unsigned index,ID3D12PipelineState *base,
                             const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc){
    if(!ms || ms->disabled || !base || desc->NumRenderTargets!=1 ||
       desc->DSVFormat!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT)return;
    // Startup recipes can alias one live PSO. Use the same exact-match
    // decision as the normal renderer, retaining the variant with a ComPtr.
    const bool startup=index==~0u;
    if(startup?ms->warmed>=TP_PSO_WARM_CAPACITY:index>=8192)return;
    auto &item=startup?ms->warm[ms->warmed]:ms->variants[index];
    if(!startup)for(unsigned i=0;i<ms->warmed;i++){
        if(ms->warm[i].base==base){item=ms->warm[i];return;}
    }
    auto p=*desc;
    p.SampleDesc={ms->samples,0};p.RasterizerState.MultisampleEnable=TRUE;
    p.CachedPSO={};
    if(SUCCEEDED(tp_ms_create_pipeline(dev,&p,item.ms.ReleaseAndGetAddressOf()))){
        item.base=base;item.format=p.RTVFormats[0];
        if(startup)++ms->warmed;
    }
}
extern "C" void tp_ms_read(List *list,Tex *resource){
    if(ms && ms->count && ms->view[0].source.Get()==resource)ms->resolve(list);
}
extern "C" void tp_ms_color_clear(){
    if(!ms)return;
    ms->dirty=false;ms->needsSeed=true;ms->pass=nullptr;
}
extern "C" void tp_ms_depth_clear(List *list,unsigned flags,float depth,unsigned char stencil){
    if(!ms)return;
    if(flags&D3D12_CLEAR_FLAG_DEPTH)ms->depth=depth;
    if(flags&D3D12_CLEAR_FLAG_STENCIL)ms->stencil=stencil;
    if((flags&3)==3){
        ms->cleanDepth=true;
        const int filter=tp_live::state().aa.load();
        const bool enabled=filter==2 || filter==4;
        if(enabled!=ms->enabled){
            ms->resolve(list);ms->enabled=enabled;ms->needsSeed=true;
        }
    }
    // Re-enabling waits for a full clear, so disabled draws need no MS depth work.
    if(!ms->enabled || ms->disabled)return;
    for(unsigned i=0;i<ms->count;i++)
        list->ClearDepthStencilView(ms->view[i].depthView,D3D12_CLEAR_FLAGS(flags),depth,stencil,0,nullptr);
}

// Called before the normal OM, descriptor and root bindings for this draw.
// A change of target can leave the main scene intact. A write to just one
// of its attachments requires a fresh seed or a fresh depth clear.
extern "C" int tp_ms_choose(ID3D12Device *dev,List *list,Tex **source,unsigned n,
                            unsigned index,ID3D12PipelineState *base,int writesColor,int usesDepth,void (*drain)()){
    if(!ms || ms->disabled)return -1;
    ms->pass=nullptr;
    if(!ms->enabled || (!writesColor && !usesDepth))return 0;
    if(!source || !ms->cleanDepth || index>=8192 || ms->variants[index].base!=base ||
       !source[0] || ms->variants[index].format!=(ms->count && ms->view[0].source.Get()==source[0]
          ?ms->fmt:source[0]->GetDesc().Format)){
        if(writesColor || usesDepth)drain();
        if(writesColor){ms->resolve(list);ms->needsSeed=true;}
        if(usesDepth)ms->cleanDepth=false;
        return 0;
    }
    if(!ms->count){
        if(!ms->allocate(dev,source,n)){
            // No MSAA commands were recorded yet. Release every partial
            // attachment, including its descriptor heaps and base reference.
            ms->discard();
            std::fprintf(stderr,"[tp-msaa] resources unavailable, retaining single sample scene\n");
            return tp_ms_disable();
        }
        for(unsigned j=0;j<n;j++)
            list->ClearDepthStencilView(ms->view[j].depthView,
                D3D12_CLEAR_FLAG_DEPTH|D3D12_CLEAR_FLAG_STENCIL,ms->depth,ms->stencil,0,nullptr);
    }
    if(n!=ms->count || source[0]!=ms->view[0].source.Get()){
        drain();
        ms->resolve(list);
        // The seed descriptors are immutable through all outstanding lists.
        std::fprintf(stderr,"[tp-msaa] scene attachments changed, reverting to original draws\n");
        return tp_ms_disable();
    }
    ms->pass=ms->variants[index].ms.Get();
    if(ms->needsSeed){drain();ms->seedBackground(list);return 2;}
    return 1;
}
// A packet keeps its own pipeline. A subsequent select may have changed
// ms->pass before we replay this uninterrupted set of draws.
extern "C" ID3D12PipelineState *tp_ms_pipeline(){
    return ms && !ms->disabled ? ms->pass : nullptr;
}
extern "C" void tp_ms_target(List *list,unsigned bank){
    auto &v=ms->view[bank];
    list->OMSetRenderTargets(1,&v.colorView,FALSE,&v.depthView);
    ms->dirty=true;
}
extern "C" void tp_ms_draw(List *list,unsigned bank,ID3D12PipelineState *base,int indexed,unsigned count){
    if(!ms || !ms->pass || bank>=ms->count)return;
    auto &v=ms->view[bank];
    list->SetPipelineState(ms->pass);
    list->OMSetRenderTargets(1,&v.colorView,FALSE,&v.depthView);
    if(indexed)list->DrawIndexedInstanced(count,1,0,0,0);
    else list->DrawInstanced(count,1,0,0);
    list->SetPipelineState(base);
    ms->dirty=true;
}
