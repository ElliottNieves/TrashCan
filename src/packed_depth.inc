/* TrashCan reads its Z24 buffer as A8R8G8B8. The observed shaders use
 * alpha + red / 256. Pack the bytes BEFORE filtering, never sample CPU VRAM
 * in place of a current depth attachment. Preserve the ordinary R32 path. */
static int tp_build_depth_alias(void) {
    if(!getenv("TP_DEPTH_ALIAS"))return 0;
    static const char shader[]=
        "Texture2D<float> z : register(t0);\n"
        "RWTexture2D<unorm float4> packed : register(u0);\n"
        "[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){\n"
        " uint w,h;packed.GetDimensions(w,h);if(id.x>=w || id.y>=h)return;\n"
        " uint d=(uint)round(saturate(z.Load(int3(id.xy,0)))*16777215.0);\n"
        " packed[id.xy]=float4((d>>8)&255,d&255,0,d>>16)/255.0;\n"
        "}\n";
    ID3DBlob *code=NULL,*err=NULL;
    HRESULT hr=D3DCompile(shader,sizeof(shader)-1,"tp_z24",NULL,NULL,"main","cs_5_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&err);
    if(err){
        fprintf(stderr,"[tp-depth] %s\n",(const char*)err->lpVtbl->GetBufferPointer(err));
        err->lpVtbl->Release(err);
    }
    if(FAILED(hr))return -1;
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc={0};
    desc.pRootSignature=g.depth_snapshot_rootsig;
    desc.CS.pShaderBytecode=code->lpVtbl->GetBufferPointer(code);
    desc.CS.BytecodeLength=code->lpVtbl->GetBufferSize(code);
    hr=g.dev->lpVtbl->CreateComputePipelineState(g.dev,&desc,&IID_ID3D12PipelineState,(void**)&tp_alias_pso);
    code->lpVtbl->Release(code);
    return SUCCEEDED(hr)?0:-1;
}
static int tp_alias_view(const rsx_dsp_texture* t, u32 current, int self_read) {
    if(!tp_alias_pso || t->location!=0 || t->format!=0xa5 || t->remap!=0xaae4)return -1;
    /* Only the matching depth surfaces in the US 01.00 draw captures.
       These use R and A from the depth plane. No stencil sampling. */
    switch(t->offset){
    case 0x06a59000: case 0x08d39000:
        if(t->width!=960 || t->height!=540)return -1;break;
    case 0x08019000: case 0x08799000: case 0x083d9000: case 0x08b59000:
        if(t->width!=640 || t->height!=360)return -1;break;
    case 0x07439000:
        if(t->width!=1024 || t->height!=1024)return -1;break;
    case 0x08f59000:
        if(t->width!=256 || t->height!=256)return -1;break;
    case 0x07339000:
        if(t->width!=512 || t->height!=512)return -1;break;
    case 0x08f99000: case 0x08fa9000:
        if(t->width!=16 || t->height!=16)return -1;break;
    default:return -1;
    }
    for(u32 i=0;i<g.n_zdepths;i++){
        const zdepth_t* src=&g.zdepths[i];
        if(src->location!=t->location || src->offset!=t->offset || !src->tex ||
           (i+1==current && !self_read) || t->width>src->w || t->height>src->h)continue;
        zdepth_t* view=&tp_zviews[i];
        if(!view->snapshot || view->snapshot_w!=t->width || view->snapshot_h!=t->height){
            D3D12_HEAP_PROPERTIES heap={0};
            heap.Type=D3D12_HEAP_TYPE_DEFAULT;
            heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC rd={0};
            rd.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            rd.Width=t->width*tp_scale;rd.Height=t->height*tp_scale;
            rd.DepthOrArraySize=rd.MipLevels=rd.SampleDesc.Count=1;
            rd.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            rd.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            ID3D12Resource* snapshot=NULL;
            if(FAILED(tp_pose_resource(g.dev,&heap,D3D12_HEAP_FLAG_NONE,
                &rd,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,NULL,&IID_ID3D12Resource,(void**)&snapshot))){
                fprintf(stderr,"[tp-depth] snapshot allocation failed\n");return -1;
            }
            if(view->snapshot)retire_texture(view->snapshot);
            view->snapshot=snapshot;view->snapshot_valid=0;
            view->snapshot_w=t->width;view->snapshot_h=t->height;
            view->snapshot_state=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            tp_pose_srv(g.dev,snapshot,NULL,srv_cpu(TP_ZSRV+i));
            tp_pose_uav(g.dev,snapshot,NULL,NULL,srv_cpu(TP_ZUAV+i));
            fprintf(stderr,"[tp-depth] alias %08x %ux%u -> %u\n",t->offset,t->width,t->height,TP_ZSRV+i);
        }
        if(!view->snapshot_valid || view->tex!=src->tex){
            view->tex=src->tex; /* non-owning */
            view->snapshot_valid=0;
            view->had_write=1;
            if(!tp_resolve_depth(1+i,view,1))return -1;
        }
        return (int)(TP_ZSRV+i);
    }
    return -1;
}
static void tp_release_aliases(void) {
    if(tp_alias_pso){tp_alias_pso->lpVtbl->Release(tp_alias_pso);tp_alias_pso=NULL;}
    for(u32 i=0;i<MAX_SURFACES;i++){
        zdepth_t* z=&tp_zviews[i];
        if(z->snapshot)z->snapshot->lpVtbl->Release(z->snapshot);
        memset(z,0,sizeof(*z));
    }
}
