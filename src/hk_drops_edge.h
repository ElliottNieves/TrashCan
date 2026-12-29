#ifndef HK_DROPS_EDGE_H
#define HK_DROPS_EDGE_H

#include "hk_drops.h"

#define HK_EDGE_FP 0x79b022598cdb7426ull
enum { HK_EDGE_LENGTH=0x1537,HK_EDGE_CAPACITY=8192 };

/* Isolate the gameplay composite. In particular the disabled and
 * additive-alpha blend variants in startup and menus must remain stock. */
static int hk_edge_target(const rsx_dsp_surface *dst,const rsx_dsp_texture t[4],
                          const u32 (*fc)[4],u32 count,const render_state_t *rs)
{
    if(count!=26 || dst->color_location[0]!=0 || dst->color_format!=8 ||
       dst->color_offset[0]!=0x06f19000 || dst->zeta_offset ||
       dst->clip_w!=960 || dst->clip_h!=540 ||
       rs->rt_count!=1 || rs->rt_fp16 || rs->color_mask!=0x01010101 ||
       rs->depth_test || rs->depth_write || rs->stencil_enable || rs->alpha_test_enable ||
       rs->blend_enable!=1 || rs->sf_rgb!=0x302 || rs->df_rgb!=0x303 ||
       rs->sf_a!=1 || rs->df_a!=0 || rs->eq_rgb!=0x8006 || rs->eq_a!=0x8006)return 0;
    if(!hk_drop_field(t[0].offset) ||
       t[0].filter!=0x02012000 || t[1].offset!=0x08fa9000 ||
       t[2].offset!=0x08d39000 || t[3].offset!=0x06c79000)return 0;
    for(int i=0;i<4;++i){
        if(!t[i].enabled || t[i].location || t[i].remap!=0xaae4 || t[i].wrap!=0x10050505 ||
           t[i].format!=(i?0xa5:0xba) || t[i].width!=(i==0?640:i==1?16:960) ||
           t[i].height!=(i==0?360:i==1?16:540))return 0;
    }
    for(int i=0;i<4;++i)if(fc[i][0]!=0x3acccccd || fc[i][1]!=0x3b360b61)return 0;
    /* The camera animates the final source alpha between zero and .6,
     * including tiny perturbations on a pan. Keep exactly that value
     * in the shader. An equality check here toggled the entire filter. */
    return fc[5][0]==0x3dcccccd && fc[6][0]==0xbe969697 && fc[12][0]==0x3e969697 &&
           fc[16][0]==0x3dcccccd && fc[21][3]<=(hk_drop_oil_field(t[0].offset)?0x3f800000u:0x3f19999au) &&
           fc[23][0]==0x3dc0c0c1 && fc[24][0]==0x3a03126f;
}

/* Evaluate the same minimum of the four scaled neighbours used by the
 * discard. Derivatives must precede all discards. Never reveal a rejected
 * pixel, move geometry or alter the specular, refraction or depth terms.
 * A surviving edge pixel keeps at least half of its original opacity.
 * Limit the ramp in both screen-space and field-space, including where
 * derivatives are dominated by a sharp discontinuity. */
static int hk_edge_source(char *out,size_t cap,const char *src,unsigned scale)
{
    if(!src || strlen(src)!=HK_EDGE_LENGTH || (scale!=2 && scale!=4))return 0;
    const char *clip=strstr(src,"    if (any(cc0.xyzw");
    const char *end=strstr(src,"    return _out;");
    if(!clip || !end || end<=clip || strstr(end+1,"    return _out;"))return 0;
    int n=snprintf(out,cap,
        "%.*s"
        "    float d=min(min(h[2].x,h[2].y),min(h[2].z,h[2].w))-fp_constants[12].x;\n"
        "    float ramp=min(fwidth(d),0.20/%u.0);\n"
        "    float coverage=(ramp>1.0e-5)?saturate(0.5+d/max(ramp,1.0e-5)):1.0;\n"
        "%.*s"
        "    _out.t0.a*=coverage;\n%s",
        (int)(clip-src),src,scale,(int)(end-clip),clip,end);
    return n>0 && (size_t)n<cap?n:0;
}

/* The second kill tests centre field thickness. Sample it before either
 * discard so every pixel used by the derivatives is active. Combine the
 * two edge coverages by minimum so they never compound. Keep geometry,
 * depth and all three original rejection tests unchanged. */
static int hk_contact_source(char *out,size_t cap,const char *src,unsigned scale)
{
    char edge[HK_EDGE_CAPACITY];
    if(!hk_edge_source(edge,sizeof(edge),src,scale))return 0;
    const char *clip=strstr(edge,"    if (any(cc0.xyzw");
    if(!clip)return 0;
    int n=snprintf(out,cap,
        "%.*s"
        "    float field=rsx_tex[0].Sample(rsx_samp[0],input.tc1.xy).w;\n"
        "    float thickness=field*fp_constants[16].x-fp_constants[23].x;\n"
        "    float limit=min(fwidth(thickness),0.20/%u.0);\n"
        "    float edge2=0.5+max(thickness,0.0)/max(limit,1.0e-5);\n"
        "    if(limit>1.0e-5) coverage=min(coverage,edge2);\n%s",
        (int)(clip-edge),edge,scale,clip);
    return n>0 && (size_t)n<cap?n:0;
}

/* Each projected footprint spans 4*scale physical texels in X and Y,
 * wider than the support of the radial mask. If such a square touches
 * the support box, it covers at least one corner of the box. The original
 * four axial samples may all miss diagonal contacts between squares.
 * Retain the centre test as well for clipped or attenuated particles. */
static int hk_corner_source(char *out,size_t cap,const char *src,unsigned scale)
{
    const hk_drops_kernel k=hk_drops_weights(scale);
    if(!k.radius || !src)return 0;
    const char *condition="    [branch] if (_o0.w > 0.0) {";
    const char *block=strstr(src,condition);
    if(!block)return 0;
    int n=snprintf(out,cap,
        "%.*s"
        "    int2 wh=int2(%u,%u);\n"
        "    int2 p=int2(floor(input.tc0.xy*wh));\n"
        "    int2 a0=clamp(p-%d,0,wh-1), a1=clamp(p+%d,0,wh-1);\n"
        "    float4 corners=float4(rsx_tex[0].Load(int3(a0,0)).a,"
             "rsx_tex[0].Load(int3(a0.x,a1.y,0)).a,"
             "rsx_tex[0].Load(int3(a1.x,a0.y,0)).a,"
             "rsx_tex[0].Load(int3(a1,0)).a);\n"
        "    [branch] if (_o0.w>0.0 || any(corners>0.0)) {%s",
        (int)(block-src),src,640*scale,360*scale,k.radius,k.radius,block+strlen(condition));
    return n>0 && (size_t)n<cap?n:0;
}

#endif
