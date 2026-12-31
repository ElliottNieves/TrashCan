// SMAA 1x on the display queue. Shared by all poses. The display fence
// retires the previous list before another descriptor is updated. No scene
// replays, temporal feedback or per-pose scratch allocations.
namespace tp_smaa {
#include "third_party/smaa/AreaTex.h"
#include "third_party/smaa/SearchTex.h"
#include "smaa_shaders.inc"

struct Filter {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline[3];
    ComPtr<ID3D12DescriptorHeap> input,output;
    ComPtr<Tex> edges,weights,area,search,upload;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout[2]{};
    UINT srvStride=0,rtvStride=0;
    bool ready=false,failed=false,uploaded=false;

    D3D12_CPU_DESCRIPTOR_HANDLE srv(unsigned i) const {
        auto h=input->GetCPUDescriptorHandleForHeapStart();
        h.ptr+=SIZE_T(i)*srvStride;return h;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE rtv(unsigned i) const {
        auto h=output->GetCPUDescriptorHandleForHeapStart();
        h.ptr+=SIZE_T(i)*rtvStride;return h;
    }
    bool init(ID3D12Device *dev){
        // One three-SRV table per draw. The input SRVs never alias that
        // pass's render target, even in unused descriptor slots.
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,3,0,0,0};
        D3D12_ROOT_PARAMETER param[2]{};
        param[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param[0].DescriptorTable={1,&range};
        param[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        param[1].Constants={0,0,6};
        D3D12_STATIC_SAMPLER_DESC samp[2]{};
        for(unsigned i=0;i<2;i++){
            auto &s=samp[i];
            s.Filter=i?D3D12_FILTER_MIN_MAG_MIP_POINT:D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            s.AddressU=s.AddressV=s.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            s.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;
            s.MaxAnisotropy=1;s.ShaderRegister=i;
        }
        D3D12_ROOT_SIGNATURE_DESC desc{2,param,2,samp,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> bytes;
        if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&bytes,nullptr)) ||
           FAILED(dev->CreateRootSignature(0,bytes->GetBufferPointer(),bytes->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=root.Get();p.VS={code_fullscreen,sizeof code_fullscreen};
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;
        p.SampleMask=~0u;p.SampleDesc.Count=1;
        auto &b=p.BlendState.RenderTarget[0];
        b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;
        b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
        b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
        b.LogicOp=D3D12_LOGIC_OP_NOOP;b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets=1;
        const D3D12_SHADER_BYTECODE ps[]={{code_edges,sizeof code_edges},
            {code_weights,sizeof code_weights},{code_blend,sizeof code_blend}};
        for(unsigned i=0;i<3;i++){
            p.PS=ps[i];
            p.RTVFormats[0]=i?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8_UNORM;
            if(FAILED(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline[i]))))return false;
        }
        return true;
    }

    bool allocate(ID3D12Device *dev,unsigned w,unsigned h){
        D3D12_DESCRIPTOR_HEAP_DESC dh{};
        dh.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        dh.NumDescriptors=9;dh.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        srvStride=dev->GetDescriptorHandleIncrementSize(dh.Type);
        if(FAILED(dev->CreateDescriptorHeap(&dh,IID_PPV_ARGS(&input))))return false;
        dh.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;dh.NumDescriptors=3;dh.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        rtvStride=dev->GetDescriptorHandleIncrementSize(dh.Type);
        if(FAILED(dev->CreateDescriptorHeap(&dh,IID_PPV_ARGS(&output))))return false;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        auto texture=[&](ComPtr<Tex>& out,UINT width,UINT height,DXGI_FORMAT format,bool lookup){
            d.Width=width;d.Height=height;d.Format=format;
            d.Flags=lookup?D3D12_RESOURCE_FLAG_NONE:D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            const auto state=lookup?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            return SUCCEEDED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,
                             nullptr,IID_PPV_ARGS(&out)));
        };
        if(!texture(edges,w,h,DXGI_FORMAT_R8G8_UNORM,false) ||
           !texture(weights,w,h,DXGI_FORMAT_R8G8B8A8_UNORM,false) ||
           !texture(area,AREATEX_WIDTH,AREATEX_HEIGHT,DXGI_FORMAT_R8G8_UNORM,true) ||
           !texture(search,SEARCHTEX_WIDTH,SEARCHTEX_HEIGHT,DXGI_FORMAT_R8_UNORM,true))return false;
        dev->CreateRenderTargetView(edges.Get(),nullptr,rtv(0));
        dev->CreateRenderTargetView(weights.Get(),nullptr,rtv(1));
        dev->CreateShaderResourceView(edges.Get(),nullptr,srv(3));
        dev->CreateShaderResourceView(area.Get(),nullptr,srv(4));
        dev->CreateShaderResourceView(search.Get(),nullptr,srv(5));
        dev->CreateShaderResourceView(weights.Get(),nullptr,srv(7));
        for(unsigned i:{1u,2u,8u})dev->CreateShaderResourceView(area.Get(),nullptr,srv(i));
        UINT64 total=0;
        for(unsigned i=0;i<2;i++){
            const auto t=(i?search:area)->GetDesc();
            total=(total+511)&~UINT64(511);
            dev->GetCopyableFootprints(&t,0,1,total,layout+i,nullptr,nullptr,nullptr);
            total=layout[i].Offset+UINT64(layout[i].Footprint.RowPitch)*t.Height;
        }
        heap.Type=D3D12_HEAP_TYPE_UPLOAD;
        d={};d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        d.Width=total;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_GENERIC_READ,
                    nullptr,IID_PPV_ARGS(&upload))))return false;
        void *ptr=nullptr;D3D12_RANGE empty{};
        if(FAILED(upload->Map(0,&empty,&ptr)))return false;
        for(unsigned i=0;i<2;i++){
            const auto &dst=layout[i];
            const UINT pitch=i?SEARCHTEX_PITCH:AREATEX_PITCH;
            const auto src=i?searchTexBytes:areaTexBytes;
            for(UINT y=0;y<dst.Footprint.Height;y++)
                std::memcpy(static_cast<BYTE*>(ptr)+dst.Offset+y*dst.Footprint.RowPitch,src+y*pitch,pitch);
        }
        upload->Unmap(0,nullptr);
        ready=true;
        std::fprintf(stderr,"[tp-smaa] 1x high %ux%u shared display pass\n",w,h);
        return true;
    }
    bool prepare(ID3D12Device *dev,UINT w,UINT h,bool surfaces){
        if(failed)return false;
        if((!root && !init(dev)) || (surfaces && !ready && !allocate(dev,w,h))){
            *this=Filter{};failed=true;
            std::fprintf(stderr,"[tp-smaa] unavailable, using FXAA\n");
            return false;
        }
        return true;
    }
    bool draw(ID3D12Device *dev,List *list,Tex *src,Tex *dst,UINT w,UINT h,UINT dw,UINT dh,float x,float y){
        if(!ready && !prepare(dev,w,h,true))return false;
        if(!uploaded){
            for(unsigned i=0;i<2;i++){
                D3D12_TEXTURE_COPY_LOCATION from{},to{};
                from.pResource=upload.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                from.PlacedFootprint=layout[i];to.pResource=i?search.Get():area.Get();
                to.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                list->CopyTextureRegion(&to,0,0,0,&from,nullptr);
                transition(list,to.pResource,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            uploaded=true;
        }else upload.Reset();
        dev->CreateShaderResourceView(src,nullptr,srv(0));
        dev->CreateShaderResourceView(src,nullptr,srv(6));
        dev->CreateRenderTargetView(dst,nullptr,rtv(2));
        transition(list,src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        const float params[]={1.f/w,1.f/h,float(w),float(h),x,y};
        ID3D12DescriptorHeap *heaps[]={input.Get()};
        list->SetDescriptorHeaps(1,heaps);
        list->SetGraphicsRootSignature(root.Get());
        list->SetGraphicsRoot32BitConstants(1,6,params,0);
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        for(unsigned i=0;i<3;i++){
            Tex* target=i==0?edges.Get():i==1?weights.Get():dst;
            const auto rest=i==2?D3D12_RESOURCE_STATE_PRESENT:D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            transition(list,target,rest,D3D12_RESOURCE_STATE_RENDER_TARGET);
            auto handle=rtv(i);
            if(!i){const float clear[4]{};list->ClearRenderTargetView(handle,clear,0,nullptr);}
            list->OMSetRenderTargets(1,&handle,FALSE,nullptr);
            list->SetPipelineState(pipeline[i].Get());
            auto table=input->GetGPUDescriptorHandleForHeapStart();
            table.ptr+=UINT64(i)*3*srvStride;
            list->SetGraphicsRootDescriptorTable(0,table);
            const UINT width=i==2?dw:w,height=i==2?dh:h;
            D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
            D3D12_RECT rect{0,0,LONG(width),LONG(height)};
            list->RSSetViewports(1,&viewport);list->RSSetScissorRects(1,&rect);
            list->DrawInstanced(3,1,0,0);
            transition(list,target,D3D12_RESOURCE_STATE_RENDER_TARGET,rest);
        }
        transition(list,src,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        return true;
    }
};
} // namespace tp_smaa
