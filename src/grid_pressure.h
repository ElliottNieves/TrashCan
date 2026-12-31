#pragma once
// Pair the X and Y gradients of two adjacent cells. All samples come
// from a private store with diagnostics disabled. The caller emits the
// final two iterations unchanged to regenerate every temporary and flag.
#include <string.h>
#include <stdlib.h>

#include "grid_bounded.h"

typedef struct {__m128 value,weight;} tp_gradient;
static inline tp_gradient tp_gradient_pair(__m128 x0,__m128 y0,__m128 x1,__m128 y1){
    __m128 a=_mm_shuffle_ps(x0,y0,0x88);
    __m128 b=_mm_shuffle_ps(x1,y1,0x88);
    tp_gradient g={_mm_shuffle_ps(a,b,0x88),_mm_shuffle_ps(a,b,0xdd)};
    return g;
}
static inline int tp_grid_pressure(uint8_t *ls,unsigned src,unsigned dst,unsigned count,
        unsigned vel,u128 lo,u128 hi,u128 z,u128 y,u128 x){
    static __declspec(thread) int use=-1;
    if(use<0)use=!getenv("TP_LEGACY_PRESSURE");
    if(!use || count!=255 || ((src|dst|vel)&15u) ||
       src<0x1020 || src>SPU_LS_SIZE-0x2020 ||
       dst>SPU_LS_SIZE-0x1000 || vel>SPU_LS_SIZE-0x1000 ||
       (dst<src+0x2020 && src-0x1020<dst+0x1000) ||
       (dst<vel+0x1000 && vel<dst+0x1000) ||
       spu__dw_get(lo,0)!=0xc1100000c1100000ull ||
       spu__dw_get(hi,0)!=0x4110000041100000ull ||
       (spu__dw_get(lo,1)|spu__dw_get(hi,1)))return 0;
    u128 put_x=spu_cwd(spu_zero(),0),put_y=spu_cwd(spu_zero(),4),put_z=spu_cwd(spu_zero(),8);
    if(memcmp(&x,&put_x,16) || memcmp(&y,&put_y,16) || memcmp(&z,&put_z,16))return 0;
    if(dst<=TP_GRID_TAIL-254*16 && tp_empty_stencil(ls,src,1) && tp_row_clear_bits(ls+vel,254)){
        // Zero gradients and velocity. Z is zero and the final store clears W.
        tp_clear_prefix(ls,dst,254);
        return 1;
    }
    // Bound both the source and the incoming velocity before any writes.
    // With |input| <= 2^20 and |factor| < 1 the weighted difference is
    // below 2^61. The reciprocal is below 2^8 and |step| < 2^-7, so
    // even the refined update stays below 2^73. No extended exponents.
    if(!tp_stencil_bounded(ls,src) || !tp_grid_bounded(ls+vel,254*16))return 0;
    u128 step=spu_splat_u32(0xbba3d70a);
    __m128 factor=tp_ps(spu_splat_u32(0x3f7f7ced));
    __m128 inv=tp_ps(spu_fi(step,spu_frest(step)));
    __m128 sign=_mm_set1_ps(-0.f),minus_step=_mm_xor_ps(tp_ps(step),sign);
    unsigned old=tp_begin_rz();
    for(unsigned off=0;off<254*16;off+=32){
        const uint8_t *p=ls+src+off;
        __m128 a=tp_stencil_read(p),b=tp_stencil_read(p+16);
        const tp_gradient minus=tp_gradient_pair(tp_stencil_read(p-16),tp_stencil_read(p-0x1020),
                                                 a,tp_stencil_read(p-0x1010));
        const tp_gradient plus=tp_gradient_pair(b,tp_stencil_read(p+0x1020),
                                                tp_stencil_read(p+32),tp_stencil_read(p+0x1030));
        __m128 neg=_mm_xor_ps(tp_stencil_mul(plus.value,factor),sign);
        __m128 diff=tp_stencil_madd(neg,minus.value,factor);
        __m128 weighted=tp_stencil_mul(plus.weight,tp_stencil_mul(minus.weight,diff));
        __m128 q=tp_stencil_mul(weighted,inv);
        __m128 correction=tp_stencil_madd(weighted,q,minus_step);
        __m128 change=tp_stencil_madd(q,correction,inv);
        __m128 motion=_mm_movelh_ps(tp_stencil_read(ls+vel+off),tp_stencil_read(ls+vel+off+16));
        __m128 v=tp_grid_limit(tp_stencil_add_ps(motion,change));
        tp_grid_mark(dst+off);
        tp_stencil_write(ls+dst+off,_mm_blend_ps(v,a,4));
        tp_grid_mark(dst+off+16);
        tp_stencil_write(ls+dst+off+16,_mm_movehl_ps(b,v));
    }
    _mm_setcsr(old);
    return 1;
}
