#ifndef HK_SHADOWS_H
#define HK_SHADOWS_H
#include <stdio.h>
#include <string.h>
#include "rsx_dispatch.h"

enum { HK_SHADOW_X=1, HK_SHADOW_Y=2 };

/* Filter only the two known *moment* buffers. In particular 0x07339000
 * and 0x07439000 are packed Z24 sources and must never be blurred. */
static int hk_shadow_match(const rsx_dsp_surface *dst, const rsx_dsp_texture *src,
                           const u32 (*fc)[4], u32 count, u32 vertices, u32 mrt)
{
    if(vertices!=6 || mrt!=1 || count!=10 || dst->color_location[0]!=0 ||
       dst->color_format!=0xb || dst->clip_w!=512 || dst->clip_h!=768 ||
       dst->zeta_offset || !src->enabled || src->location!=0 ||
       src->format!=0xba || src->width!=512 || src->height!=768 ||
       src->remap!=0xaae4 || src->wrap!=0x10010101) return 0;
    /* The structural PSO key deliberately omits buffered constant values.
       Include eligibility in the key on every draw, even after PSO hits. */
    static const float offset[4]={1.0f/512,1.0f/512,1,4};
    static const float four[4]={4,0,0,0},zero[4]={0,0,0,0};
    for(unsigned i=0;i<10;++i)
        if(memcmp(fc[i],i==6?four:i==9?zero:offset,sizeof(offset)))return 0;
    return (src->offset==0x07b39000 && dst->color_offset[0]==0x07839000) ||
           (src->offset==0x07839000 && dst->color_offset[0]==0x07b39000);
}

/* The first moment target alternates. The min clamp makes X then Y and
 * Y then X different at corners. Anchor X to the conversion draw every
 * frame and require an unbroken run of alternating targets. */
typedef struct { u32 frame,expected,passes; } hk_shadow_chain;
static u32 hk_shadow_next(hk_shadow_chain *chain, u32 frame,
                          const rsx_dsp_surface *dst,const rsx_dsp_texture *src,
                          const u32 (*fc)[4],u32 count,u32 vertices,u32 mrt)
{
    const u32 out=dst->color_offset[0];
    if(count==6 && vertices==6 && mrt==1 && dst->color_location[0]==0 &&
       dst->color_format==0xb && dst->clip_w==512 && dst->clip_h==768 &&
       !dst->zeta_offset && (out==0x07839000 || out==0x07b39000) &&
       src->enabled && src->location==0 && src->format==0xa5 &&
       src->remap==0xaae4 && src->wrap==0x10010101 && src->width==src->height &&
       ((src->offset==0x07339000 && src->width==512) ||
        (src->offset==0x07439000 && src->width==1024)) && fc[0][0]==0x3b800000u){
        *chain=(hk_shadow_chain){frame,out,0};
        return 0;
    }
    if(chain->expected && frame==chain->frame && chain->expected==src->offset &&
       chain->passes<4 && hk_shadow_match(dst,src,fc,count,vertices,mrt)){
        chain->expected=out;
        return (chain->passes++&1u)?HK_SHADOW_Y:HK_SHADOW_X;
    }
    chain->expected=0;
    return 0;
}

typedef struct { unsigned n, numerator, denominator, radius; } hk_shadow_kernel;

/* The game applies two or four crosses, clamping each result to its centre.
 * Each cross has weights 1/17 at the centre and 4/17 at each neighbour.
 * At 4x those neighbours are 4/6 real pixels away. Replace each pair by
 * dense X and Y tent filters. Match the pair's *linear* variance before
 * the min operation: (16/17 or 36/17) * scale^2, in physical pixels.
 * A tent of half-width n has variance (n^2-1)/6. Interpolate two adjacent
 * tent widths for exact normalization and variance with positive weights.
 * The nonlinear result intentionally differs near discontinuities. */
static hk_shadow_kernel hk_shadow_weights(unsigned axis,unsigned scale)
{
    const unsigned goal=17+(axis==HK_SHADOW_Y?216:96)*scale*scale;
    unsigned n=1;
    while(17*(n+1)*(n+1)<=goal)++n;
    const unsigned delta=goal-17*n*n;
    return (hk_shadow_kernel){n,delta,17*(2*n+1),n-1+(delta!=0)};
}

static int hk_shadow_source(char *src,size_t capacity,unsigned axis,unsigned scale)
{
    if((axis!=HK_SHADOW_X && axis!=HK_SHADOW_Y) ||
       (scale!=1 && scale!=2 && scale!=4))return 0;
    const hk_shadow_kernel k=hk_shadow_weights(axis,scale);
    /* Use the game's sampler (including address mode), at mip zero on
       single-level moment targets. Keep the VS varying slots unchanged.
       Accumulating deltas gives exactly zero correction on flat regions. */
    const int length=snprintf(src,capacity,
        "#define N %u\n#define R %u\n#define MIX (%u.0/%u.0)\n"
        "Texture2D<float4> moments:register(t0);\n"
        "SamplerState gameSampler:register(s0);\n"
        "struct PSInput { float4 position:SV_POSITION; float4 col0:COLOR0;"
        " float4 col1:COLOR1; float4 fog:FOG; float4 tc0:TEXCOORD0; };\n"
        "float2 readAt(float2 uv){return moments.SampleLevel(gameSampler,uv,0).xy;}\n"
        "float4 main(PSInput input):SV_TARGET {\n"
        " uint w,h; moments.GetDimensions(w,h);\n"
        " float2 stepUV=float2(%u,%u)/float2(w,h), uv=input.tc0.xy;\n"
        " float2 c=readAt(uv); precise float2 sum=c;\n"
        " [unroll] for(int i=1;i<=R;++i){\n"
        "   float a=float(N-i)/float(N*N), b=float(N+1-i)/float((N+1)*(N+1));\n"
        "   float2 d=i*stepUV;\n"
        "   sum+=lerp(a,b,MIX)*((readAt(uv-d)-c)+(readAt(uv+d)-c));\n"
        " }\n"
        " float2 xy=min(c,sum); return float4((xy==xy)?xy:float2(0,0),0,0);\n"
        "}\n",
        k.n,k.radius,k.numerator,k.denominator,(unsigned)(axis==HK_SHADOW_X),
        (unsigned)(axis==HK_SHADOW_Y));
    return length>0 && (size_t)length<capacity?length:0;
}
#endif
