#include "hk_shadows.h"
static int hk_shadow_ready;
static unsigned hk_shadow_logged;
static char hk_shadow_text[2][2048];
static hk_shadow_chain hk_shadow_order;

static int hk_shadow_warm(u32 axis)
{
    char *src=hk_shadow_text[axis-1];
    const u32 length=(u32)hk_shadow_source(src,sizeof(hk_shadow_text[0]),axis,tp_scale);
    if(!length)return 0;
    const u64 hash=fnv1a(src,length,1469598103934665603ull);
    ID3DBlob *code=shader_blob_cache_find(&g.ps_blobs,src,length,hash,NULL,NULL);
    if(code){code->lpVtbl->Release(code);return 1;}
    code=shader_disk_cache_load('P',src,length,hash);
    if(!code){
        ID3DBlob *errors=NULL;
        const HRESULT hr=D3DCompile(src,length,"hk_shadows",NULL,NULL,"main","ps_5_0",
                                    0,0,&code,&errors);
        if(errors){
            fprintf(stderr,"[tp-shadows] %s\n",(const char*)errors->lpVtbl->GetBufferPointer(errors));
            errors->lpVtbl->Release(errors);
        }
        if(FAILED(hr) || !code){
            if(code)code->lpVtbl->Release(code);
            return 0;
        }
        shader_disk_cache_store('P',src,length,hash,code);
    }
    const int ok=shader_blob_cache_insert(&g.ps_blobs,src,length,hash,code)==SHADER_BLOB_INSERTED;
    code->lpVtbl->Release(code);
    return ok;
}

static void hk_shadows_init(void)
{
    hk_shadow_ready=0;
    hk_shadow_logged=0;
    hk_shadow_order=(hk_shadow_chain){0};
    const char *setting=getenv("TP_HIGH_SHADOWS");
    if((!setting || strcmp(setting,"1")) && (!getenv("TP_INTERACTIVE") || tp_scale<2))return;
    if(!hk_shadow_warm(HK_SHADOW_X) || !hk_shadow_warm(HK_SHADOW_Y)){
        fprintf(stderr,"[tp-shadows] preparation failed, retaining original filters\n");
        return;
    }
    hk_shadow_ready=1;
    fprintf(stderr,"[tp-shadows] prepared scale=%u taps=%u,%u\n",tp_scale,
        2*hk_shadow_weights(HK_SHADOW_X,tp_scale).radius+1,
        2*hk_shadow_weights(HK_SHADOW_Y,tp_scale).radius+1);
}

static u32 hk_shadow_pass(u32 vertices,u32 mrt)
{
    if(!hk_shadow_ready)return 0;
    extern int tp_live_shadows(void);
    static u32 choice_frame=~0u;
    static int enabled;
    if(choice_frame!=g_ld_frames){choice_frame=g_ld_frames;enabled=tp_live_shadows();}
    if(!enabled){hk_shadow_order.expected=0;return 0;}
    if(vertices!=6 || (g.fp_constants.count!=10 && g.fp_constants.count!=6) ||
       !ld_fp_constants_buffered()){
        hk_shadow_order.expected=0;
        return 0;
    }
    rsx_dsp_surface dst;
    rsx_dsp_texture src;
    rsx_dsp_get_surface(&g.rsx,&dst);
    rsx_dsp_get_texture(&g.rsx,0,&src);
    return hk_shadow_next(&hk_shadow_order,g_ld_frames,&dst,&src,g.fp_constants.values,
                          g.fp_constants.count,vertices,mrt);
}

static int hk_shadow_original(const char *source)
{
    const u32 n=(u32)strlen(source);
    return n==0xc0b && fnv1a(source,n,1469598103934665603ull)==0xbee52dfd9f4960cbull;
}
