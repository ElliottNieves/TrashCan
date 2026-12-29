#include "hk_drops.h"

static char hk_drops_text[HK_DROPS_CAPACITY];
static const char *hk_drops_original;
static int hk_drops_trace;
static u32 hk_drops_seen;

static int hk_drops_prepare(const char *original)
{
    const int n=hk_drops_source(hk_drops_text,sizeof(hk_drops_text),original,tp_scale);
    if(!n)return 0;
    const u64 hash=fnv1a(hk_drops_text,(u32)n,1469598103934665603ull);
    ID3DBlob *blob=shader_blob_cache_find(&g.ps_blobs,hk_drops_text,(u32)n,hash,NULL,NULL);
    if(blob){blob->lpVtbl->Release(blob);return 1;}
    blob=shader_disk_cache_load('P',hk_drops_text,(u32)n,hash);
    if(!blob){
        ID3DBlob *err=NULL;
        const HRESULT hr=D3DCompile(hk_drops_text,n,"hk_drops",NULL,NULL,"main","ps_5_0",
                                    0,0,&blob,&err);
        if(err){
            fprintf(stderr,"[tp-drops] %s\n",(const char*)err->lpVtbl->GetBufferPointer(err));
            err->lpVtbl->Release(err);
        }
        if(FAILED(hr) || !blob){
            if(blob)blob->lpVtbl->Release(blob);
            return 0;
        }
        shader_disk_cache_store('P',hk_drops_text,(u32)n,hash,blob);
    }
    int ok=shader_blob_cache_insert(&g.ps_blobs,hk_drops_text,(u32)n,hash,blob)==SHADER_BLOB_INSERTED;
    blob->lpVtbl->Release(blob);
    return ok;
}

static void hk_drops_init(void)
{
    const char *env=getenv("TP_SMOOTH_DROPS");
    const int enabled=env && !strcmp(env,"1");
    env=getenv("TP_TRACE_DROPS");
    hk_drops_trace=env && !strcmp(env,"1");
    hk_drops_original=NULL;
    hk_drops_seen=0;
    if(!enabled || !hk_drops_weights(tp_scale).radius)return;
    /* Cache entries retain independent source copies until renderer teardown.
       No disk lookup or on-demand compilation in a water draw. */
    for(u32 i=0;i<g.ps_blobs.count;++i){
        const shader_blob_t *e=&g.ps_blobs.entries[i];
        if(e->hash!=HK_DROPS_FP || e->source_length!=HK_DROPS_LENGTH ||
           fnv1a(e->source,e->source_length,1469598103934665603ull)!=HK_DROPS_FP)continue;
        if(hk_drops_prepare(e->source)){
            hk_drops_original=e->source;
            fprintf(stderr,"[tp-drops] prepared scale=%u radius=%d\n",
                    tp_scale,hk_drops_weights(tp_scale).radius);
            return;
        }
    }
    fprintf(stderr,"[tp-drops] missing translation or preparation failed, retaining original filter\n");
}

static int hk_drops_pass(u32 count,u32 control,const render_state_t *rs)
{
    if((!hk_drops_original && !hk_drops_trace) || count!=6 || !ld_fp_constants_buffered())return 0;
    const u32 n=g.fp_constants.count;
    const int filter=control==0x04008440 && n==7;
    const int composite=control==0x03008480 && n==26;
    if(!filter && !(hk_drops_trace && composite))return 0;
    rsx_dsp_texture t;
    rsx_dsp_get_texture(&g.rsx,0,&t);
    if(!hk_drop_field(t.offset))return 0;
    rsx_dsp_surface dst;
    rsx_dsp_get_surface(&g.rsx,&dst);
    const int eligible=filter && !rs->blend_enable && rs->color_mask==0x01000000 &&
        !rs->depth_test && !rs->depth_write && rs->rt_fp16 &&
        hk_drops_target(&dst,&t,g.fp_constants.values,n,count,rs->rt_count);
    const u32 variant=rs->blend_enable?(rs->df_a?2:1):0;
    const u32 bit=(t.offset==0x081f9000?1u:2u)<<(composite?2+2*variant:0);
    if(hk_drops_trace && !(hk_drops_seen&bit)){
        hk_drops_seen|=bit;
        rsx_dsp_texture t1,t2,t3;
        rsx_dsp_get_texture(&g.rsx,1,&t1);
        rsx_dsp_get_texture(&g.rsx,2,&t2);
        rsx_dsp_get_texture(&g.rsx,3,&t3);
        fprintf(stderr,"[tp-drops] %s frame=%u src=%08x,%08x,%08x,%08x sampler=%08x "
                "dst=%08x z=%08x mrt=%u mask=%08x blend=%u rgb=%04x/%04x/%04x "
                "alpha=%04x/%04x/%04x eligible=%d\n",filter?"filter":"composite",
                g_ld_frames,t.offset,t1.offset,t2.offset,t3.offset,t.filter,
                dst.color_offset[0],dst.zeta_offset,rs->rt_count,rs->color_mask,rs->blend_enable,
                rs->sf_rgb,rs->df_rgb,rs->eq_rgb,rs->sf_a,rs->df_a,rs->eq_a,eligible);
    }
    return hk_drops_original && eligible;
}
