#ifndef HK_DROPS_H
#define HK_DROPS_H

#include <stdio.h>
#include <string.h>
#include "rsx_dispatch.h"

/* Both liquids use two private 640x360 targets each. Never filter
 * between liquids or substitute the water material in the oil composite. */
static inline int hk_drop_oil_field(u32 offset){
    return offset==0x085b9000 || offset==0x08979000;
}
static inline int hk_drop_field(u32 offset){
    return offset==0x081f9000 || offset==0x07e39000 || hk_drop_oil_field(offset);
}
static int hk_drops_target(const rsx_dsp_surface *dst,const rsx_dsp_texture *t,
                           const u32 (*fc)[4],u32 count,u32 vertices,u32 mrt)
{
    if(vertices!=6 || mrt!=1 || count!=7 || dst->color_location[0]!=0 ||
       dst->color_format!=0xb || dst->clip_w!=640 || dst->clip_h!=360 ||
       !t->enabled || t->location!=0 || t->remap!=0xaae4 || t->format!=0xba ||
       t->width!=640 || t->height!=360 || t->wrap!=0x10010101)return 0;
    const float step[]={1.0f/640,1.0f/360};
    if(memcmp(&fc[0][0],step,4) || memcmp(&fc[1][1],step+1,4) ||
       fc[2][0] || memcmp(&fc[3][0],step,4) || memcmp(&fc[4][1],step+1,4) ||
       memcmp(fc[5],step,8) || fc[6][0]!=0x3f000000u)return 0;
    const u32 out=dst->color_offset[0];
    return (t->offset==0x081f9000 && out==0x07e39000 && dst->zeta_offset==0x08019000) ||
           (t->offset==0x07e39000 && out==0x081f9000 && dst->zeta_offset==0x083d9000) ||
           (t->offset==0x085b9000 && out==0x08979000 && dst->zeta_offset==0x08b59000) ||
           (t->offset==0x08979000 && out==0x085b9000 && dst->zeta_offset==0x08799000);
}

/* The original axial cross has second moment scale^2/2 in each axis.
 * Fit a radial compact paraboloid max(0,A-B*(x*x+y*y)) on the physical
 * pixel grid to that moment. Positive integer coefficients give exact
 * symmetry and preserve constant water depth after normalization. */
typedef struct { int radius,a,b,norm; } hk_drops_kernel;
static hk_drops_kernel hk_drops_weights(unsigned scale)
{
    if(scale==2)return (hk_drops_kernel){3,200,17,3728};
    /* At 3x the 89 taps with x*x+y*y <= 26 solve
       sum((2*x*x-9)*(A-B*(x*x+y*y))) = 0 at A/B = 12416/459. */
    if(scale==3)return (hk_drops_kernel){5,12416,459,526684};
    if(scale==4)return (hk_drops_kernel){6,4081,85,307845};
    return (hk_drops_kernel){0};
}

static int hk_drops_weight(hk_drops_kernel k,int x,int y)
{
    int w=k.a-k.b*(x*x+y*y);
    return w>0?w:0;
}

enum { HK_DROPS_LENGTH=0xa94,HK_DROPS_CAPACITY=12288 };
#define HK_DROPS_FP 0x2b1d9386772e34c9ull

/* Derive from the locally translated shader so RGB, secondary outputs,
 * reflection and all guest bindings are retained. Only the alpha of the
 * filtered water field changes. Texture2D.GatherAlpha orders its 2x2
 * block BL,BR,TR,TL. Centre the block at a texel corner. */
static int hk_drops_source(char *src,size_t cap,const char *original,unsigned scale)
{
    const hk_drops_kernel k=hk_drops_weights(scale);
    if(!k.radius || !original || strlen(original)!=HK_DROPS_LENGTH)return 0;
    const char *end=strstr(original,"    _out.t0 = ");
    if(!end || (size_t)(end-original)>=cap)return 0;
    size_t used=(size_t)(end-original);
    memcpy(src,original,used);
#define HK_DROPS_APPEND(...) do { \
        int n=snprintf(src+used,cap-used,__VA_ARGS__); \
        if(n<0 || (size_t)n>=cap-used)return 0; \
        used+=(size_t)n; \
    } while(0)
    /* Skip the expensive neighbourhood on dry pixels. The downstream
       lighting shader rejects pixels unless all four neighbouring
       alpha values exceed its strictly positive water threshold. */
    HK_DROPS_APPEND(
        "    [branch] if (_o0.w > 0.0) {\n"
        "      uint dw,dh; rsx_tex[0].GetDimensions(dw,dh);\n"
        "      if(dw==%u && dh==%u) {\n"
        "        float2 size=float2(dw,dh);\n"
        "        float2 c=(floor(input.tc0.xy*size)+1.0)/size;\n"
        "        float a=0.0;\n",640*scale,360*scale);
    for(int y=-k.radius;y<=k.radius;y+=2){
        for(int x=-k.radius;x<=k.radius;x+=2){
            int bl=hk_drops_weight(k,x,y+1),br=hk_drops_weight(k,x+1,y+1);
            int tr=hk_drops_weight(k,x+1,y),tl=hk_drops_weight(k,x,y);
            if(bl+br+tr+tl)
                HK_DROPS_APPEND("        a+=dot(rsx_tex[0].GatherAlpha(rsx_samp[0],c,int2(%d,%d)),"
                                "float4(%d,%d,%d,%d));\n",x,y,bl,br,tr,tl);
        }
    }
    HK_DROPS_APPEND("        _o0.w=a/%d.0;\n      }\n    }\n%s",k.norm,end);
#undef HK_DROPS_APPEND
    return (int)used;
}

#endif
