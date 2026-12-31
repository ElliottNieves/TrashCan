#pragma once
#include <stdlib.h>
#include "grid_bounded.h"

// Only private, disjoint 256-cell rows. The lifted final four iterations
// overwrite all scratch registers before the next branch.
static inline int tp_field_layout(unsigned src,unsigned dst,unsigned count){
    static __declspec(thread) int enabled=-1;
    if(enabled<0)enabled=!getenv("TP_LEGACY_GRID_FIELDS");
    return enabled && count==255 && !((src|dst)&15u) &&
           src>=0x1020 && src<=SPU_LS_SIZE-0x2020 && dst<=SPU_LS_SIZE-0x1000 &&
           (src+0x2020<=dst || dst+0x1000<=src-0x1020);
}

static inline void tp_field_store(uint8_t *ls,unsigned dst,__m128 v){
    tp_grid_mark(dst);
    _mm_storeu_si128((__m128i_u *)(ls+dst),tp_swap(_mm_castps_si128(v)));
}

// 0x65dd00. Each component uses the same sequence of five taps. Keep
// the first fused operation and three single-precision adds in order.
// All factors are < 1, so even the unscaled sum is below 2^23.
static inline int tp_grid_smooth(uint8_t *ls,unsigned src,unsigned dst,unsigned count,u128 limit){
    if(spu__dw_get(limit,0)!=0x3f8000003f800000ull ||
       spu__dw_get(limit,1)!=0x3f8000003f800000ull || !tp_field_layout(src,dst,count))return 0;
    if(dst<=TP_GRID_TAIL-252*16 && tp_empty_stencil(ls,src,0)){
        tp_clear_prefix(ls,dst,252);
        return 1;
    }
    if(!tp_stencil_bounded(ls,src))return 0;
    __m128 center=tp_ps(spu_splat_u32(0x3dcccccc)),scale=tp_ps(spu_splat_u32(0x3e79c18f));
    unsigned old=tp_begin_rz();
    for(unsigned off=0;off<252*16;off+=16){
        const uint8_t *p=ls+src+off;
        __m128 s=tp_stencil_madd(tp_stencil_read(p-16),tp_stencil_read(p),center);
        s=tp_stencil_add_ps(s,tp_stencil_read(p+16));
        s=tp_stencil_add_ps(s,tp_stencil_read(p-0x1020));
        s=tp_stencil_add_ps(s,tp_stencil_read(p+0x1020));
        s=_mm_min_ps(_mm_set1_ps(1.f),tp_stencil_mul(s,scale));
        tp_field_store(ls,dst+off,_mm_andnot_ps(_mm_cmpeq_ps(s,_mm_setzero_ps()),s));
    }
    _mm_setcsr(old);
    return 1;
}

typedef struct {__m128 x,y,z;} tp_field_vectors;
static inline tp_field_vectors tp_field_read4(const uint8_t *p){
    __m128 a=tp_stencil_read(p),b=tp_stencil_read(p+16);
    __m128 c=tp_stencil_read(p+32),d=tp_stencil_read(p+48);
    _MM_TRANSPOSE4_PS(a,b,c,d);
    tp_field_vectors v={a,b,c};
    return v;
}

// 0x67de00. Four horizontal and vertical differences. The two weighted
// products are below 2^61, and multiplying the sum by the central weight
// and the refined reciprocal stays below 2^92. Preserve raw Z and form
// negative Y by flipping the sign *after* the positive-zero fixup.
static inline int tp_grid_divergence(uint8_t *ls,unsigned src,unsigned dst,unsigned count,unsigned sp){
    if((sp&15u) || !tp_field_layout(src,dst,count))return 0;
    if(dst<=TP_GRID_TAIL-252*16 && tp_empty_stencil(ls,src,0)){
        // Even on an empty field, the sign flip and fourth word survive.
        const __m128i empty=tp_swap(_mm_castps_si128(_mm_setr_ps(0.f,-0.f,0.f,1.f)));
        tp_grid_mark(dst+251*16);
        for(unsigned i=0;i<252;i++)
            _mm_storeu_si128((__m128i_u*)(ls+dst+16*i),empty);
        return 1;
    }
    if(!tp_stencil_bounded(ls,src))return 0;
    u128 step=spu_splat_u32(0x3c23d70a);
    __m128 inv=tp_ps(spu_fi(step,spu_frest(step)));
    __m128 sign=_mm_set1_ps(-0.f),minus_step=_mm_xor_ps(tp_ps(step),sign);
    unsigned old=tp_begin_rz();
    for(unsigned off=0;off<252*16;off+=64){
        const uint8_t *p=ls+src+off;
        tp_field_vectors left=tp_field_read4(p-16),right=tp_field_read4(p+16);
        tp_field_vectors up=tp_field_read4(p-0x1020),down=tp_field_read4(p+0x1020);
        __m128 z=tp_field_read4(p).z;
        __m128 dx=tp_stencil_mul(tp_stencil_sub_ps(left.x,right.x),left.z);
        __m128 dy=tp_stencil_mul(tp_stencil_sub_ps(up.y,down.y),up.z);
        __m128 s=tp_stencil_madd(tp_stencil_mul(dy,down.z),dx,right.z);
        __m128 weighted=tp_stencil_mul(tp_stencil_mul(s,z),_mm_set1_ps(0.5f));
        __m128 q=tp_stencil_mul(weighted,inv);
        __m128 correction=tp_stencil_madd(weighted,q,minus_step);
        __m128 x=tp_stencil_madd(q,correction,inv);
        x=_mm_andnot_ps(_mm_cmpeq_ps(x,_mm_setzero_ps()),x);
        __m128 y=_mm_xor_ps(x,sign),w=_mm_set1_ps(1.f);
        _MM_TRANSPOSE4_PS(x,y,z,w);
        tp_field_store(ls,dst+off,x);
        tp_field_store(ls,dst+off+16,y);
        tp_field_store(ls,dst+off+32,z);
        tp_field_store(ls,dst+off+48,w);
    }
    _mm_setcsr(old);
    return 1;
}
