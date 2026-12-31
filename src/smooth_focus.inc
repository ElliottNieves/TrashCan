/* Optional colour-only replacement for the 01.00 focus pyramid. The stock
 * cross filter reads at +/- one guest texel. At 4x every repetition reads
 * the same one of sixteen interleaved grids, even with a linear sampler.
 * Keep all five guest draws and their original half-float attachments.
 * Average the 3x3 source footprint once, then do two separable Gaussians.
 * The stock kernel has per-axis variance 2/5 per pass. Two sigma-one
 * Gaussians give approximately the same total variance in guest pixels.
 */
#include "lens_focus.h"
extern int tp_live_lens(void);
static int tp_is_focus_mix(const rsx_dsp_surface *dst,u32 vertices);
static char tp_lens_src[2][TP_LENS_CAP];
static int tp_lens_status[2];
static const char *tp_lens_program(const char *original) {
    const u32 bytes=(u32)strlen(original);
    int v=tp_lens_variant(fnv1a(original,bytes,1469598103934665603ull),bytes);
    if(v<0)return original;
    if (tp_lens_status[v]<0) return original;
    char *src=tp_lens_src[v];
    if (tp_lens_status[v]) return src;
    tp_lens_status[v]=-1;
    const u32 n=(u32)tp_build_focus(src,original,v);
    if (!n) return original;
    const u64 hash=fnv1a(src,(u32)n,1469598103934665603ull);
    ID3DBlob *code=shader_blob_cache_find(&g.ps_blobs,src,n,hash,NULL,NULL);
    if (!code) {
        code=shader_disk_cache_load('P',src,n,hash);
        if (!code) {
            ID3DBlob *errors=NULL;
            HRESULT hr=D3DCompile(src,n,"tp_lens",NULL,NULL,"main","ps_5_0",0,0,&code,&errors);
            if (errors) {
                fprintf(stderr,"[tp-no-blur] %s\n",(const char*)errors->lpVtbl->GetBufferPointer(errors));
                errors->lpVtbl->Release(errors);
            }
            if (FAILED(hr) || !code) {
                if (code) code->lpVtbl->Release(code);
                fprintf(stderr,"[tp-no-blur] compilation failed, retaining normal focus\n");
                return original;
            }
            shader_disk_cache_store('P',src,n,hash,code);
        }
        if (shader_blob_cache_insert(&g.ps_blobs,src,n,hash,code)!=SHADER_BLOB_INSERTED) {
            code->lpVtbl->Release(code);
            return original;
        }
    }
    code->lpVtbl->Release(code);
    tp_lens_status[v]=1;
    fprintf(stderr,"[tp-no-blur] prepared variant %d\n",v);
    return src;
}
enum { TP_FOCUS_DOWN = 1, TP_FOCUS_X, TP_FOCUS_Y, TP_FOCUS_SHARP };
static int tp_focus_enabled;
static unsigned tp_focus_seen;
static char tp_focus_src[3][2048];

static void tp_prepare_focus(void) {
    tp_focus_enabled = 0;
    tp_focus_seen = 0;
    const char *setting = getenv("TP_SMOOTH_FOCUS");
    if (!setting || !*setting || !strcmp(setting, "0")) return;
    static const char shader[] =
        "#define PASS %u\n"
        "#define SCALE %u\n"
        "Texture2D<float4> scene : register(t0);\n"
        "struct PSInput {\n"
        " float4 position:SV_POSITION; float4 col0:COLOR0; float4 col1:COLOR1;\n"
        " float4 fog:FOG; float4 tc0:TEXCOORD0;\n"
        "};\n"
        "float3 readAt(int2 p, int2 hi) {\n"
        " return scene.Load(int3(clamp(p,int2(0,0),hi),0)).rgb;\n"
        "}\n"
        "float4 main(PSInput input):SV_TARGET {\n"
        " uint w,h; scene.GetDimensions(w,h);\n"
        " int2 hi=int2(w,h)-1, p=int2(input.tc0.xy*float2(w,h));\n"
        " float3 sum=0; float norm=0;\n"
        "#if PASS == 1\n"
        " [unroll] for(int y=-1;y<=1;++y)\n"
        "  [unroll] for(int x=-1;x<=1;++x) sum+=readAt(p+int2(x,y),hi);\n"
        " norm=9.0;\n"
        "#else\n"
        " int2 axis=PASS==2 ? int2(1,0) : int2(0,1);\n"
        " [unroll] for(int i=-3*SCALE;i<=3*SCALE;++i) {\n"
        "  float weight=exp(-0.5*float(i*i)/float(SCALE*SCALE));\n"
        "  sum+=weight*readAt(p+i*axis,hi); norm+=weight;\n"
        " }\n"
        "#endif\n"
        " return float4(sum/norm,1.0);\n"
        "}\n";
    /* Warm the same source-keyed blob cache as the translated shaders.
       A compile/cache failure leaves all draws on the standard path. */
    for (u32 pass=TP_FOCUS_DOWN; pass<=TP_FOCUS_Y; ++pass) {
        char *src=tp_focus_src[pass-1];
        const int n=snprintf(src,sizeof(tp_focus_src[0]),shader,pass,tp_scale);
        if (n<=0 || (size_t)n>=sizeof(tp_focus_src[0])) return;
        const u64 hash=fnv1a(src,(u32)n,1469598103934665603ull);
        /* The launcher's warm bank can already contain these exact passes.
           Keep a unique entry so pipeline replay can resolve its source key. */
        ID3DBlob *code=shader_blob_cache_find(&g.ps_blobs,src,(u32)n,hash,NULL,NULL);
        if (code) {
            code->lpVtbl->Release(code);
            continue;
        }
        code=shader_disk_cache_load('P',src,(u32)n,hash);
        if (!code) {
            ID3DBlob *errors=NULL;
            HRESULT hr=D3DCompile(src,n,"tp_focus",NULL,NULL,"main","ps_5_0",
                                  0,0,&code,&errors);
            if (errors) {
                fprintf(stderr,"[tp-focus] %s\n",(const char*)errors->lpVtbl->GetBufferPointer(errors));
                errors->lpVtbl->Release(errors);
            }
            if (FAILED(hr) || !code) {
                if (code) code->lpVtbl->Release(code);
                fprintf(stderr,"[tp-focus] retaining original blur, compile failed\n");
                return;
            }
            shader_disk_cache_store('P',src,(u32)n,hash,code);
        }
        const int ready=shader_blob_cache_insert(&g.ps_blobs,src,(u32)n,hash,code)==SHADER_BLOB_INSERTED;
        code->lpVtbl->Release(code);
        if (!ready) {
            fprintf(stderr,"[tp-focus] retaining original blur, cache full\n");
            return;
        }
    }
    tp_focus_enabled=1;
    memset(tp_lens_status,0,sizeof(tp_lens_status));
    // Prime both live settings on startup when their source is in the bank.
    for (u32 i=0,count=g.ps_blobs.count;i<count;++i) {
        const shader_blob_t *b=&g.ps_blobs.entries[i];
        if (tp_lens_variant(b->hash,b->source_length)>=0){tp_lens_program(b->source);}
    }
    fprintf(stderr,"[tp-focus] smooth colour prepared scale=%u\n",tp_scale);
}

static u32 tp_focus_pass(u32 vertices) {
    if (!tp_focus_enabled || vertices!=6) return 0;
    if (g.fp_constants.count!=11) {
        int mode=tp_live_lens();
        if ((g.fp_constants.count==13 || g.fp_constants.count==18) && mode==2) {
            rsx_dsp_surface mix;
            rsx_dsp_get_surface(&g.rsx,&mix);
            if (tp_is_focus_mix(&mix,vertices)) return TP_FOCUS_SHARP;
        }
        return 0;
    }
    rsx_dsp_surface dst;
    rsx_dsp_get_surface(&g.rsx,&dst);
    if (dst.color_location[0]!=0 || dst.color_format!=0xb ||
        dst.clip_w!=320 || dst.clip_h!=180 || dst.zeta_offset!=0) return 0;
    rsx_dsp_texture src;
    rsx_dsp_get_texture(&g.rsx,0,&src);
    if (!src.enabled || src.location!=0 || src.remap!=0xaae4) return 0;
    const u32 out=dst.color_offset[0];
    if (src.offset==0x06c79000 && src.width==960 && src.height==540 &&
        src.format==0xa5 && out==0x071b9000) return TP_FOCUS_DOWN;
    if (src.width==320 && src.height==180 && src.format==0xba) {
        if (src.offset==0x071b9000 && out==0x07139000) return TP_FOCUS_X;
        if (src.offset==0x07139000 && out==0x071b9000) return TP_FOCUS_Y;
    }
    return 0;
}

static const char *tp_focus_program(u32 pass,const char *original) {
    if (!pass) return original;
    if (pass==TP_FOCUS_SHARP) return tp_lens_program(original);
    const u32 n=(u32)strlen(original);
    /* The RGB-only five-tap shader. Do not replace the similar min-filter
       on the focus mask, packed Z conversion, lighting or shadow programs. */
    if (n!=0xaff || fnv1a(original,n,1469598103934665603ull)!=0x2a86c4ea83b74993ull)
        return original;
    if (!(tp_focus_seen & (1u<<pass))) {
        tp_focus_seen |= 1u<<pass;
        fprintf(stderr,"[tp-focus] matched pass=%u frame=%u\n",pass,g_ld_frames);
    }
    return tp_focus_src[pass-1];
}

/* Only the upsampled mask and soft colour get linear filtering. The full
   resolution sharp image and packed depth keep their original samplers. */
static int tp_is_focus_mix(const rsx_dsp_surface *dst,u32 vertices) {
    if (tp_focus_seen!=0x0eu || vertices!=6 || dst->color_location[0]!=0 ||
        dst->color_offset[0]!=0x06f19000 || dst->clip_w!=960 || dst->clip_h!=540 ||
        dst->color_format!=8 || dst->zeta_offset!=0) return 0;
    rsx_dsp_texture tex[4];
    for (u32 i=0;i<4;++i) {
        rsx_dsp_get_texture(&g.rsx,i,&tex[i]);
        if (!tex[i].enabled || tex[i].location!=0 || tex[i].remap!=0xaae4) return 0;
        if (i&1) {
            if (tex[i].format!=0xba || tex[i].width!=320 || tex[i].height!=180) return 0;
        } else if (tex[i].format!=0xa5 || tex[i].width!=960 || tex[i].height!=540) return 0;
    }
    return tex[0].offset==0x06a59000 && tex[2].offset==0x06c79000 &&
           tex[3].offset==0x071b9000 &&
           (tex[1].offset==0x07239000 || tex[1].offset==0x072b9000);
}
