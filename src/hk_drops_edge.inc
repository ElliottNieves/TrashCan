#include "hk_drops_edge.h"

static char hk_corner_text[HK_DROPS_CAPACITY],hk_edge_text[HK_EDGE_CAPACITY];
static const char *hk_edge_origin;
static int hk_edge_filter_ok,hk_edge_logged,hk_corner_ok;

static int hk_edge_warm(const char *src,int n)
{
    if(n<=0)return 0;
    const u64 hash=fnv1a(src,(u32)n,1469598103934665603ull);
    ID3DBlob *blob=shader_blob_cache_find(&g.ps_blobs,src,(u32)n,hash,NULL,NULL);
    if(blob){blob->lpVtbl->Release(blob);return 1;}
    blob=shader_disk_cache_load('P',src,(u32)n,hash);
    if(!blob){
        ID3DBlob *err=NULL;
        HRESULT hr=D3DCompile(src,n,"hk_drop_edge",NULL,NULL,"main","ps_5_0",0,0,&blob,&err);
        if(err){
            fprintf(stderr,"[tp-drops-edge] %s\n",(const char*)err->lpVtbl->GetBufferPointer(err));
            err->lpVtbl->Release(err);
        }
        if(FAILED(hr) || !blob){
            if(blob)blob->lpVtbl->Release(blob);
            return 0;
        }
        shader_disk_cache_store('P',src,(u32)n,hash,blob);
    }
    const int ok=shader_blob_cache_insert(&g.ps_blobs,src,(u32)n,hash,blob)==SHADER_BLOB_INSERTED;
    blob->lpVtbl->Release(blob);
    return ok;
}

#include "hk_waterline.inc"

static void hk_edge_init(void)
{
    hk_corner_ok=hk_edge_filter_ok=hk_edge_logged=0;
    hk_edge_origin=NULL;
    hk_line_enabled=hk_line_draw=0;
    if(!hk_drops_original)return;
    const char *opt=getenv("TP_DROPS_CORNERS");
    if(opt && !strcmp(opt,"1")){
        int n=hk_corner_source(hk_corner_text,sizeof(hk_corner_text),hk_drops_text,tp_scale);
        hk_corner_ok=hk_edge_warm(hk_corner_text,n);
        fprintf(stderr,"[tp-drops-edge] corners prepared=%d\n",hk_corner_ok);
    }
    opt=getenv("TP_DROPS_EDGE");
    if(!opt || strcmp(opt,"1"))return;
    for(u32 i=0;i<g.ps_blobs.count;++i){
        const shader_blob_t *e=&g.ps_blobs.entries[i];
        if(e->hash!=HK_EDGE_FP || e->source_length!=HK_EDGE_LENGTH ||
           fnv1a(e->source,e->source_length,1469598103934665603ull)!=HK_EDGE_FP)continue;
        int n=hk_edge_source(hk_edge_text,sizeof(hk_edge_text),e->source,tp_scale);
        if(hk_edge_warm(hk_edge_text,n)){hk_edge_origin=e->source;hk_line_start();}
        break;
    }
    fprintf(stderr,"[tp-drops-edge] coverage prepared=%d\n",hk_edge_origin!=NULL);
}

static int hk_edge_pass(u32 count,u32 control,const render_state_t *rs)
{
    hk_line_draw=0;
    if(!hk_edge_origin || !hk_edge_filter_ok || count!=6 || control!=0x03008480 ||
       !ld_fp_constants_buffered() || g.fp_constants.count!=26)return 0;
    rsx_dsp_surface dst;
    rsx_dsp_texture t[4];
    rsx_dsp_get_surface(&g.rsx,&dst);
    for(u32 i=0;i<4;++i)rsx_dsp_get_texture(&g.rsx,i,&t[i]);
    int valid=hk_edge_target(&dst,t,g.fp_constants.values,g.fp_constants.count,rs);
    // Both materials get the coverage filter. Oil must not inherit the
    // water profile, even when both are visible in a single frame.
    hk_line_draw=(valid && hk_line_enabled) ? (hk_drop_oil_field(t[0].offset)?2:1):0;
    return valid;
}
