#include "shader_registers.inc"
// Time the renderer's existing D3D work. Only active for instrumented runs.
extern unsigned cellGcm_flip_request_count(void);
static void tp_shader_cost(const char *name,LARGE_INTEGER start,LARGE_INTEGER end,HRESULT hr){
    LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
    fprintf(stderr,"[tp-shader] %u %u %s %.4f %08lx\n",cellGcm_flip_request_count(),
        g_ld_frames,name,1000.0*(end.QuadPart-start.QuadPart)/hz.QuadPart,(unsigned long)hr);
}
static HRESULT tp_compile(LPCVOID source,SIZE_T length,LPCSTR name,const D3D_SHADER_MACRO *defs,
 ID3DInclude *includes,LPCSTR mainfn,LPCSTR model,UINT a,UINT b,ID3DBlob **code,ID3DBlob **err){
    LARGE_INTEGER start,end;
    const int record=getenv("TP_SHADER_TIMING")!=NULL;
    if(record)QueryPerformanceCounter(&start);
    HRESULT hr=tp_compile_raw(source,length,name,defs,includes,mainfn,model,a,b,code,err);
    if(record){QueryPerformanceCounter(&end);tp_shader_cost(name?name:model,start,end,hr);}
    return hr;
}
static HRESULT tp_timed_pipeline(ID3D12Device *dev,const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc,
                                 REFIID id,void **out,const char *kind){
    LARGE_INTEGER start,end;
    const int record=getenv("TP_SHADER_TIMING")!=NULL;
    if(record)QueryPerformanceCounter(&start);
    HRESULT hr=dev->lpVtbl->CreateGraphicsPipelineState(dev,desc,id,out);
    if(record){QueryPerformanceCounter(&end);tp_shader_cost(kind,start,end,hr);}
    return hr;
}
static HRESULT tp_make_pipeline(ID3D12Device *dev,const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc,REFIID id,void **out){
    return tp_timed_pipeline(dev,desc,id,out,"pipeline");
}
/* Keep coverage pipeline misses visible in the same timeline as their
 * base pipelines. A warm base does not imply its MSAA variant was warm. */
HRESULT tp_ms_create_pipeline(ID3D12Device *dev,const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc,
                              ID3D12PipelineState **out){
    return tp_timed_pipeline(dev,desc,&IID_ID3D12PipelineState,(void**)out,"pipeline-msaa");
}
// The vertex worker calls tp_compile_raw directly and reports its timing on join.
#define D3DCompile(...) tp_compile(__VA_ARGS__)
