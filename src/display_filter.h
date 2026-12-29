// Optional final pass, after scene rendering. Output coordinates compensate
// for the HWND stretch so circles and the full HUD survive any client size.
#include "aspect.h"
#include "smaa_filter.h"
struct DisplayFilter {
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12DescriptorHeap> inputs,outputs;
    HWND window{};
    bool fxaa=false,smaa=false,expanded=false;
    tp_smaa::Filter spatial;
    unsigned width=0,height=0;
    static constexpr const char *code=R"(
Texture2D<float4> frame:register(t0);
SamplerState edgeClamp:register(s0);
cbuffer View:register(b0){float2 fit;float2 texel;uint enabled;}
struct V {float4 pos:SV_Position;float2 uv:TEXCOORD;};
V vs(uint i:SV_VertexID){
    V v;
    v.uv=float2((i<<1)&2,i&2);
    v.pos=float4(v.uv*float2(2,-2)+float2(-1,1),0,1);
    return v;
}
float4 readFrame(float2 uv){return frame.SampleLevel(edgeClamp,uv,0);}
float luma(float3 c){return dot(c,float3(.299,.587,.114));}
float4 ps(V input):SV_Target {
    if(enabled==2)return readFrame(clamp(input.uv*fit,texel*.5,fit-texel*.5));
    float2 uv=(input.uv-.5)*fit+.5;
    if(any(uv<0)||any(uv>1))return float4(0,0,0,1);
    float4 center=readFrame(uv);
    if(!enabled)return center;
    float m=luma(center.rgb);
    float tl=luma(readFrame(uv-texel).rgb), br=luma(readFrame(uv+texel).rgb);
    float tr=luma(readFrame(uv+texel*float2(1,-1)).rgb);
    float bl=luma(readFrame(uv+texel*float2(-1,1)).rgb);
    float lo=min(m,min(min(tl,tr),min(bl,br)));
    float hi=max(m,max(max(tl,tr),max(bl,br)));
    if(hi-lo<max(.035,.105*hi))return center;
    float2 dir=float2(bl+br-tl-tr,tl+bl-tr-br);
    float bias=max(1.0/128,(tl+tr+bl+br)/32);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+bias),-8,8)*texel;
    float3 narrow=.5*(readFrame(uv-dir/6).rgb+readFrame(uv+dir/6).rgb);
    float3 wide=.5*narrow+.25*(readFrame(uv-dir*.5).rgb+readFrame(uv+dir*.5).rgb);
    float y=luma(wide);
    return float4((y<lo||y>hi)?narrow:wide,center.a);
}
)";
    bool init(ID3D12Device *dev,IDXGISwapChain3 *swap,unsigned w,unsigned h,unsigned samples=1,DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM,bool overlay=false){
        width=w;height=h;expanded=tp_expand_probe()!=0;
        if(swap)swap->GetHwnd(&window);
        auto aa=std::getenv("TP_AA");
        fxaa=aa && !_stricmp(aa,"FXAA");
        smaa=aa && !_stricmp(aa,"SMAA");
        // Compile no shaders at the point of selection. The overlay and
        // MSAA background seed share this helper but never use this pass.
        if(swap && (smaa || std::getenv("TP_INTERACTIVE")) && !spatial.init(dev)){
            spatial={};spatial.failed=true;
            std::fprintf(stderr,"[tp-smaa] startup failed, using FXAA when selected\n");
        }
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        heap.NumDescriptors=1;
        if(FAILED(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&inputs))))return false;
        heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        if(FAILED(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&outputs))))return false;
        D3D12_DESCRIPTOR_RANGE range{};range.RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;range.NumDescriptors=1;
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable={1,&range};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,5};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc=D3D12_COMPARISON_FUNC_ALWAYS;sampler.MaxAnisotropy=1;
        D3D12_ROOT_SIGNATURE_DESC desc{2,params,1,&sampler,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> bin,msg;
        static ComPtr<ID3DBlob> vs,ps;
        if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&bin,&msg)) ||
           FAILED(dev->CreateRootSignature(0,bin->GetBufferPointer(),bin->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
        if((!vs && FAILED(D3DCompile(code,strlen(code),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,&vs,&msg))) ||
           (!ps && FAILED(D3DCompile(code,strlen(code),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,&ps,&msg)))){
            if(msg)std::fprintf(stderr,"[tp-display] %s\n",(char*)msg->GetBufferPointer());
            return false;
        }
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=root.Get();p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;p.SampleMask=~0u;
        auto& b=p.BlendState.RenderTarget[0];
        b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
        b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;
        b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        if(overlay){
            b.BlendEnable=TRUE;
            b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_INV_SRC_ALPHA;
        }
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_ALWAYS;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets=1;p.RTVFormats[0]=format;p.SampleDesc.Count=samples;
        p.RasterizerState.MultisampleEnable=samples>1;
        return SUCCEEDED(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&pipeline)));
    }
    struct View {float x,y,dx,dy;unsigned enabled;};
    // Coordinates of the selected monitor inside the actual Windows client.
    // Both passes use this same rectangle, even during F11 or a window resize.
    struct Canvas {float clientW,clientH,left,top,w,h;};
    Canvas canvas(float cw,float ch) const {
        float w=cw,h=ch;
        // Fit once in physical pixels. The swap buffer can have a
        // different aspect from both the game and the client window.
        float x=expanded?float(width):16.f,y=expanded?float(height):9.f;
        if(cw*y>ch*x)w=ch*x/y;
        else if(cw*y<ch*x)h=cw*y/x;
        return {cw,ch,(cw-w)*.5f,(ch-h)*.5f,w,h};
    }
    Canvas clientCanvas() const {
        RECT bounds{};
        if(window && GetClientRect(window,&bounds) && bounds.right>0 && bounds.bottom>0)
            return canvas(float(bounds.right),float(bounds.bottom));
        return canvas(float(width),float(height));
    }
    View mapping(unsigned sw,unsigned sh,const Canvas& c) const {
        // Keep the presentation and the overlay on the same rectangle.
        return {c.clientW/c.w,c.clientH/c.h,
                1.f/sw,1.f/sh,fxaa?1u:0u};
    }
    bool draw(ID3D12Device *dev,List *list,Tex *src,Tex *bb,unsigned sw,unsigned sh,const Canvas& c){
        if(!pipeline)return false;
        auto view=mapping(sw,sh,c);
        if(smaa){
            if(spatial.draw(dev,list,src,bb,sw,sh,width,height,view.x,view.y))return true;
            view.enabled=1; // allocation or pipeline fallback
        }
        if(!view.enabled && width==sw && height==sh && view.x==1 && view.y==1)return false;
        // The presentation fence completes before this descriptor pair is reused.
        auto rtv=outputs->GetCPUDescriptorHandleForHeapStart();
        dev->CreateRenderTargetView(bb,nullptr,rtv);
        dev->CreateShaderResourceView(src,nullptr,inputs->GetCPUDescriptorHandleForHeapStart());
        transition(list,src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        transition(list,bb,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);
        triangle(list,inputs.Get(),rtv,&view);
        transition(list,bb,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);
        transition(list,src,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        return true;
    }
    void triangle(List *list,ID3D12DescriptorHeap *input,D3D12_CPU_DESCRIPTOR_HANDLE rtv,const void *constants,D3D12_VIEWPORT *custom=nullptr){
        list->SetPipelineState(pipeline.Get());list->SetGraphicsRootSignature(root.Get());
        ID3D12DescriptorHeap *heap=input;list->SetDescriptorHeaps(1,&heap);
        list->SetGraphicsRootDescriptorTable(0,input->GetGPUDescriptorHandleForHeapStart());
        list->SetGraphicsRoot32BitConstants(1,5,constants,0);
        D3D12_VIEWPORT vp{0,0,float(width),float(height),0,1};D3D12_RECT rect{0,0,LONG(width),LONG(height)};
        if(custom)vp=*custom;
        list->RSSetViewports(1,&vp);list->RSSetScissorRects(1,&rect);
        list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);list->DrawInstanced(3,1,0,0);
    }
};

