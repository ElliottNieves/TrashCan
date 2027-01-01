/* Experimental, on the renderer thread only. TP_PSO_RECORD=1 emits recipes.
 * TP_PSO_WARM points to a bank made by pso_warm.py. Nothing loaded here can
 * enter g.psos without the live build_pso path and an exact descriptor match.
 * The shader cache retains immutable ID3DBlob storage until renderer shutdown. */
#include <stddef.h>
#include "pso_limits.h"
#include "pso_plan.h"
enum { TP_PLAN_COUNT=sizeof(tp_plan)/sizeof(tp_plan[0]) };
_Static_assert(TP_PLAN_COUNT<=TP_PSO_PLAN_LIMIT,"Review startup pipeline budget");
typedef struct {
    u64 vs, ps;
    u32 nv, np, mask, packed;
    render_state_t state;
} tp_pso_recipe;
typedef struct { u64 check; tp_pso_recipe recipe; } tp_pso_row;
_Static_assert(sizeof(render_state_t)==32*sizeof(u32) && sizeof(tp_pso_row)==168,
               "Review the renderer PSO recipe format");
typedef struct {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc;
    D3D12_INPUT_ELEMENT_DESC inputs[16];
    ID3D12PipelineState *object;
} tp_pso_slot;
static struct {
    tp_pso_slot slots[TP_PSO_LIMIT+TP_PLAN_COUNT];
    u32 count, hits;
    int record;
} tp_warm;

static u64 tp_pso_check(const tp_pso_recipe *r) {
    return fnv1a(r,sizeof(*r),1469598103934665603ull);
}
static int tp_pso_valid(const tp_pso_recipe *r) {
    const render_state_t *s=&r->state;
    return r->nv && r->nv<=262144 && r->np && r->np<=262144 &&
        r->mask<=0xffff && r->packed<=1 && s->rt_count>=1 && s->rt_count<=4 &&
        s->rt_fp16<=1 && s->blend_enable<=1 && s->depth_test<=1 &&
        s->depth_write<=1 && s->cull_enable<=1 && s->stencil_enable<=1 &&
        s->stencil_two_sided<=1;
}
static ID3DBlob *tp_pso_blob(const shader_blob_cache_t *bank,u64 hash,u32 n) {
    ID3DBlob *result=NULL;
    for(u32 i=0;i<bank->count;i++) {
        const shader_blob_t *e=&bank->entries[i];
        if(e->hash!=hash || e->source_length!=n)continue;
        if(result || !e->blob)return NULL; /* Ambiguous name */
        result=e->blob;
    }
    return result;
}
/* Mirror only the renderer's ATTR + triangle variant. No D3D pointers, code,
 * native cache data, input spans, or arbitrary DXGI values come from disk. */
static int tp_pso_describe(tp_pso_slot *slot,const tp_pso_recipe *r) {
    if(!tp_pso_valid(r) || !g.rootsig_x || !g.depth)return 0;
    ID3DBlob *vs=tp_pso_blob(&g.vs_blobs,r->vs,r->nv);
    ID3DBlob *ps=tp_pso_blob(&g.ps_blobs,r->ps,r->np);
    if(!vs || !ps)return 0;
    memset(slot,0,sizeof(*slot));
    D3D12_GRAPHICS_PIPELINE_STATE_DESC *d=&slot->desc;
    d->pRootSignature=g.rootsig_x;
    d->VS.pShaderBytecode=vs->lpVtbl->GetBufferPointer(vs);
    d->VS.BytecodeLength=vs->lpVtbl->GetBufferSize(vs);
    d->PS.pShaderBytecode=ps->lpVtbl->GetBufferPointer(ps);
    d->PS.BytecodeLength=ps->lpVtbl->GetBufferSize(ps);
    u32 n=0;
    for(u32 a=0;a<16;a++)if(r->mask&(1u<<a)) {
        D3D12_INPUT_ELEMENT_DESC e={"ATTR",a,DXGI_FORMAT_R32G32B32A32_FLOAT,0,
            (r->packed?n:a)*16u,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0};
        slot->inputs[n++]=e;
    }
    d->InputLayout.pInputElementDescs=n?slot->inputs:NULL;
    d->InputLayout.NumElements=n;
    apply_render_state(d,&r->state);
    d->SampleMask=0xffffffffu;
    d->PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d->NumRenderTargets=r->state.rt_count;
    for(u32 j=0;j<d->NumRenderTargets;j++)
        d->RTVFormats[j]=r->state.rt_fp16?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
    d->SampleDesc.Count=1;
    return 1;
}
/* Only the input-list address can vary. Root and bytecode storage must be
 * identical in this process, even for a matching source hash. Differences in
 * padding or future state fields simply force normal PSO creation. */
static int tp_pso_matches(const tp_pso_slot *slot,const D3D12_GRAPHICS_PIPELINE_STATE_DESC *live) {
    const D3D12_GRAPHICS_PIPELINE_STATE_DESC *want=&slot->desc;
    const size_t offset=offsetof(D3D12_GRAPHICS_PIPELINE_STATE_DESC,InputLayout)+
                        offsetof(D3D12_INPUT_LAYOUT_DESC,pInputElementDescs);
    const size_t end=offset+sizeof(live->InputLayout.pInputElementDescs);
    if(memcmp(want,live,offset) || memcmp((const char*)want+end,(const char*)live+end,sizeof(*live)-end))return 0;
    if(!live->InputLayout.NumElements)return !live->InputLayout.pInputElementDescs;
    if(!live->InputLayout.pInputElementDescs || live->InputLayout.NumElements>16)return 0;
    for(u32 i=0;i<live->InputLayout.NumElements;i++) {
        const D3D12_INPUT_ELEMENT_DESC *a=&live->InputLayout.pInputElementDescs[i],*b=&slot->inputs[i];
        if(!a->SemanticName || strcmp(a->SemanticName,"ATTR") || a->SemanticIndex!=b->SemanticIndex ||
           a->Format!=b->Format || a->InputSlot!=b->InputSlot || a->AlignedByteOffset!=b->AlignedByteOffset ||
           a->InputSlotClass!=b->InputSlotClass || a->InstanceDataStepRate!=b->InstanceDataStepRate)return 0;
    }
    return 1;
}
static void tp_pso_record(const D3D12_GRAPHICS_PIPELINE_STATE_DESC *pd,tp_pso_recipe *r) {
    if(pd->InputLayout.NumElements>16)return;
    for(u32 i=0;i<pd->InputLayout.NumElements;i++) {
        const D3D12_INPUT_ELEMENT_DESC *in=&pd->InputLayout.pInputElementDescs[i];
        if(in->SemanticIndex>=16)return;
        r->mask|=1u<<in->SemanticIndex;
        if(in->AlignedByteOffset!=16u*in->SemanticIndex)r->packed=1;
    }
    /* Alpha test is already encoded by the final shader and constants. */
    r->state.alpha_test_enable=r->state.alpha_func=r->state.alpha_ref_raw=r->state.alpha_ref_format=0;
    tp_pso_slot check;
    if(!tp_pso_describe(&check,r) || !tp_pso_matches(&check,pd)) {
        fprintf(stderr,"[tp-pso] unsupported req=%u frame=%u\n",cellGcm_flip_request_count(),g_ld_frames);
        return;
    }
    const char hex[]="0123456789abcdef";
    char text[sizeof(*r)*2+1];
    for(size_t i=0;i<sizeof(*r);i++) {
        unsigned c=((const unsigned char*)r)[i];
        text[2*i]=hex[c>>4];text[2*i+1]=hex[c&15];
    }
    text[sizeof(text)-1]=0;
    fprintf(stderr,"[tp-pso-record] v1 %u %u %016llx %s\n",cellGcm_flip_request_count(),g_ld_frames,
            (unsigned long long)tp_pso_check(r),text);
}
static HRESULT tp_pso_create(const D3D12_GRAPHICS_PIPELINE_STATE_DESC *pd,ID3D12PipelineState **out,
                             const render_state_t *state,u64 vs,u64 ps,u32 nv,u32 np) {
    for(u32 i=0;i<tp_warm.count;i++) {
        tp_pso_slot *s=&tp_warm.slots[i];
        if(!tp_pso_matches(s,pd))continue;
        s->object->lpVtbl->AddRef(s->object); /* g.psos owns this reference */
        *out=s->object;
        ++tp_warm.hits;
        fprintf(stderr,"[tp-pso-hit] %u %u slot=%u hits=%u\n",
                cellGcm_flip_request_count(),g_ld_frames,i,tp_warm.hits);
        return S_OK;
    }
    HRESULT hr=tp_make_pipeline(g.dev,pd,&IID_ID3D12PipelineState,(void**)out);
    if(tp_warm.record && SUCCEEDED(hr) && *out) {
        tp_pso_recipe r={vs,ps,nv,np,0,0,*state};
        tp_pso_record(pd,&r);
    }
    return hr;
}
static void tp_pso_stop(void) {
    for(u32 i=0;i<tp_warm.count;i++) {
        ID3D12PipelineState *obj=tp_warm.slots[i].object;
        obj->lpVtbl->Release(obj);
    }
    tp_warm.count=tp_warm.hits=tp_warm.record=0;
}
static u32 tp_pso_read(const wchar_t *file,tp_pso_row *rows) {
    FILE *f=_wfopen(file,L"rb");
    if(!f)return 0;
    char magic[8];
    u32 n=0;
    int ok=fread(magic,1,sizeof(magic),f)==sizeof(magic) && !memcmp(magic,"TPPSO01",8) &&
        fread(&n,sizeof(n),1,f)==1 && n>0 && n<=TP_PSO_LIMIT &&
        fread(rows,sizeof(*rows),n,f)==n && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(!ok)return 0;
    for(u32 i=0;i<n;i++)
        if(!tp_pso_valid(&rows[i].recipe) || tp_pso_check(&rows[i].recipe)!=rows[i].check)return 0;
    return n;
}
static u32 tp_pso_rescale(tp_pso_row *rows,u32 count);
static void tp_pso_start(void) {
    tp_pso_stop();
    const char *record=getenv("TP_PSO_RECORD");
    tp_warm.record=record && !strcmp(record,"1");
    wchar_t file[MAX_PATH];
    DWORD size=GetEnvironmentVariableW(L"TP_PSO_WARM",file,MAX_PATH);
    if(size>=MAX_PATH || (size && !wcscmp(file,L"0")))return;
    if(!size && !tp_warm.record)return;
    LARGE_INTEGER hz,a,b;
    QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&a);
    tp_pso_row rows[TP_PSO_LIMIT+TP_PLAN_COUNT];
    u32 n=size?tp_pso_read(file,rows):0;
    if(size && !n)fprintf(stderr,"[tp-pso] unreadable history, ignoring it\n");
    /* Keep the player's entire validated bank. New installs have none, so
       also prepare common descriptors from locally available shaders. */
    if(tp_warm.record && !getenv("TP_NO_PSO_PLAN")){
        for(u32 i=0;i<TP_PLAN_COUNT;i++){
            tp_pso_recipe r={tp_plan[i].vs,tp_plan[i].ps,tp_plan[i].nv,tp_plan[i].np,
                             tp_plan[i].mask,tp_plan[i].packed,tp_plan_states[tp_plan[i].state]};
            u32 j=0;
            while(j<n && memcmp(&rows[j].recipe,&r,sizeof r))++j;
            if(j==n)rows[n++]=(tp_pso_row){tp_pso_check(&r),r};
        }
    }
    if(!n)return;
    u32 changed=tp_pso_rescale(rows,n);
    if(changed)fprintf(stderr,"[tp-pso-scale] scale=%u adapted=%u\n",tp_scale,changed);
    u32 aliases=0,skipped=0,failed=0,unavailable=0;
    for(u32 i=0;i<n;i++) {
        tp_pso_slot *s=&tp_warm.slots[tp_warm.count];
        if(!tp_pso_describe(s,&rows[i].recipe)){
            /* A regional plan can refer to programs absent from this copy. */
            const tp_pso_recipe *r=&rows[i].recipe;
            if(!tp_pso_blob(&g.vs_blobs,r->vs,r->nv) || !tp_pso_blob(&g.ps_blobs,r->ps,r->np))
                ++unavailable;
            else ++skipped;
            continue;
        }
        u32 j=0;
        while(j<tp_warm.count && !tp_pso_matches(&tp_warm.slots[j],&s->desc))++j;
        if(j<tp_warm.count){++aliases;continue;}
        HRESULT hr=tp_make_pipeline(g.dev,&s->desc,&IID_ID3D12PipelineState,(void**)&s->object);
        if(SUCCEEDED(hr) && s->object){
#ifdef TP_SCENE_MSAA
            if(tp_samples)tp_ms_compile(g.dev,~0u,s->object,&s->desc);
#endif
            ++tp_warm.count;
        }
        else ++failed;
    }
    QueryPerformanceCounter(&b);
    fprintf(stderr,"[tp-pso] recipes=%u ready=%u ms=%.3f aliases=%u skipped=%u failed=%u unavailable=%u\n",
            n,tp_warm.count,1000.0*(b.QuadPart-a.QuadPart)/hz.QuadPart,aliases,skipped,failed,unavailable);
}
