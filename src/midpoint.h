// Optional presentation-only compute path. Called only by the display worker
// after its last fence, so the two input descriptors and scratch can be reused.
struct Midpoint {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12DescriptorHeap> views;
    ComPtr<ID3D12PipelineState> search,warp;
    ComPtr<Tex> field,result;
    ID3D12Device* dev=nullptr;
    UINT stride=0,w=0,h=0;
    D3D12_CPU_DESCRIPTOR_HANDLE slot(unsigned index){
        auto handle=views->GetCPUDescriptorHandleForHeapStart();
        handle.ptr+=index*stride;
        return handle;
    }
    bool pipeline(const char* entry,ComPtr<ID3D12PipelineState>& pso){
        static const char shader[] =
#include "midpoint_shader.inc"
        ;
        ComPtr<ID3DBlob> code,msg;
        if(FAILED(D3DCompile(shader,sizeof(shader)-1,"midpoint",nullptr,nullptr,entry,"cs_5_1",
                             D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&msg))){
            if(msg)std::fprintf(stderr,"[tp-midpoint] %s\n",static_cast<char*>(msg->GetBufferPointer()));
            return false;
        }
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature=root.Get();
        desc.CS={code->GetBufferPointer(),code->GetBufferSize()};
        return SUCCEEDED(dev->CreateComputePipelineState(&desc,IID_PPV_ARGS(&pso)));
    }
    bool init(ID3D12Device* device,D3D12_RESOURCE_DESC texture){
        dev=device;
        w=static_cast<UINT>(texture.Width);h=texture.Height;
        if(w*9!=h*16)return false;
        D3D12_DESCRIPTOR_RANGE ranges[2]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,2,0,0,0},
                                          {D3D12_DESCRIPTOR_RANGE_TYPE_UAV,2,0,0,2}};
        D3D12_ROOT_PARAMETER table{};
        table.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        table.DescriptorTable={2,ranges};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.MaxAnisotropy=1;sampler.MaxLOD=D3D12_FLOAT32_MAX;
        D3D12_ROOT_SIGNATURE_DESC desc{1,&table,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> data,error;
        if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&data,&error)) ||
           FAILED(dev->CreateRootSignature(0,data->GetBufferPointer(),data->GetBufferSize(),IID_PPV_ARGS(&root))) ||
           !pipeline("Search",search) || !pipeline("Synthesize",warp))return false;
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,4,
                                            D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
        if(FAILED(dev->CreateDescriptorHeap(&heapDesc,IID_PPV_ARGS(&views))))return false;
        stride=dev->GetDescriptorHandleIncrementSize(heapDesc.Type);
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        constexpr unsigned count=240*135+1;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width=count*16;
        buffer.Height=buffer.DepthOrArraySize=buffer.MipLevels=buffer.SampleDesc.Count=1;
        buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        buffer.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&texture,
                  D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&result))) ||
           FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,
                  D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&field))))return false;
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
        uav.ViewDimension=D3D12_UAV_DIMENSION_BUFFER;
        uav.Buffer.NumElements=count;
        uav.Buffer.StructureByteStride=16;
        dev->CreateUnorderedAccessView(field.Get(),nullptr,&uav,slot(2));
        dev->CreateUnorderedAccessView(result.Get(),nullptr,nullptr,slot(3));
        return true;
    }
    Tex* encode(List* list,Tex* a,Tex* b){
        dev->CreateShaderResourceView(a,nullptr,slot(0));
        dev->CreateShaderResourceView(b,nullptr,slot(1));
        for(auto* input:{a,b})transition(list,input,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        transition(list,result.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[]={views.Get()};
        list->SetDescriptorHeaps(1,heaps);
        list->SetComputeRootSignature(root.Get());
        list->SetComputeRootDescriptorTable(0,views->GetGPUDescriptorHandleForHeapStart());
        list->SetPipelineState(search.Get());
        list->Dispatch(30,17,1);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        barrier.UAV.pResource=field.Get();
        list->ResourceBarrier(1,&barrier);
        list->SetPipelineState(warp.Get());
        list->Dispatch((w+7)/8,(h+7)/8,1);
        for(auto* input:{a,b})transition(list,input,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        transition(list,result.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COMMON);
        return result.Get();
    }
};
