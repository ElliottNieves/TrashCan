#pragma once
// Used only from the three verified 0x838 advection loops inside tp_begin_rz.
// All inputs for this cell must have magnitude <= 2^20. With |x|,|y|<1
// the three linear interpolations have magnitude <= 9*2^20 and the
// greatest possible gain (variant 2) is <= 2^80. No intermediate reaches
// extended exponents. DAZ and FTZ still apply at every arithmetic boundary.
// An intermediate -0 can affect only another zero's sign in this sequence.
// Normalize every stored zero, including those resulting from underflow.
// On the first outlier leave THIS cell and the remainder to the regular loop.
#include <stdlib.h>
static __declspec(thread) int tp_advect_fast_mode=-1;
static inline int tp_advect_fast_enabled(void){
    if(__builtin_expect(tp_advect_fast_mode<0,0)){
        const char *v=getenv("TP_ADVECT_FAST");
        tp_advect_fast_mode=v && atoi(v)>0;
    }
    return tp_advect_fast_mode;
}
// Same volatile arithmetic as grid_math.h. In particular the compiler
// cannot contract one of the original multiplies or fold it at default RNE.
static inline __m128 tp_adv_mul(__m128 a,__m128 b){
    __m128 r;
#ifdef TP_SSE_GRID
    r=tp_sse_mul(a,b);
#else
    __asm__ volatile("vmulps %2,%1,%0":"=x"(r):"x"(a),"x"(b));
#endif
    return r;
}
static inline __m128 tp_adv_sub(__m128 a,__m128 b){
    __m128 r;
#ifdef TP_SSE_GRID
    r=tp_sse_sub(a,b);
#else
    __asm__ volatile("vsubps %2,%1,%0":"=x"(r):"x"(a),"x"(b));
#endif
    return r;
}
static inline __m128 tp_adv_lerp(__m128 a,__m128 b,__m128 t){
    __m128 delta=tp_adv_sub(b,a);
#ifdef TP_SSE_GRID
    a=tp_sse_madd(delta,t,a);
#else
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(a):"x"(delta),"x"(t));
#endif
    return a;
}
static inline __m128i tp_adv_abs(__m128 v){
    return _mm_and_si128(_mm_castps_si128(v),_mm_set1_epi32(0x7fffffff));
}
static inline int tp_adv_large(__m128i mag){
    return _mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(mag,_mm_set1_epi32(0x49800000))));
}
static inline unsigned tp_advect_prefix(uint8_t *ls,unsigned base,unsigned dst,
                                       unsigned velocity,__m128 mul,__m128 factor,int variant){
    unsigned off=0;
    for(;off<255u*16;off+=16){
        __m128 vel=tp_ps(tp_load(ls,velocity+off));
        if(__builtin_expect(tp_adv_large(tp_adv_abs(vel))!=0,0))break;
        __m128 u=tp_adv_mul(vel,mul);
        u=_mm_max_ps(_mm_set1_ps(-9.f),_mm_min_ps(_mm_set1_ps(9.f),u));
        __m128 p;
#ifdef TP_SSE_GRID
        p=tp_sse_add(u,_mm_set1_ps(10.f));
#else
        __asm__ volatile("vaddps %2,%1,%0":"=x"(p):"x"(u),"x"(_mm_set1_ps(10.f)));
#endif
        __m128i ij=_mm_cvttps_epi32(p);
        __m128 frac=tp_adv_sub(p,_mm_cvtepi32_ps(ij));
        __m128 x=_mm_shuffle_ps(frac,frac,0), y=_mm_shuffle_ps(frac,frac,0x55);
        unsigned dx=(unsigned)_mm_cvtsi128_si32(ij)-10u;
        unsigned dy=(unsigned)_mm_extract_epi32(ij,1)-10u;
        unsigned pos=base+off+16u*(dx+276u*dy);
        __m128 a=tp_ps(tp_load(ls,pos)), b=tp_ps(tp_load(ls,pos+16));
        __m128 c=tp_ps(tp_load(ls,pos+0x1140)), d=tp_ps(tp_load(ls,pos+0x1150));
        __m128i ab=_mm_max_epi32(tp_adv_abs(a),tp_adv_abs(b));
        __m128i cd=_mm_max_epi32(tp_adv_abs(c),tp_adv_abs(d));
        if(__builtin_expect(tp_adv_large(_mm_max_epi32(ab,cd))!=0,0))break;
        __m128 top=tp_adv_lerp(a,b,x);
        __m128 bot=tp_adv_lerp(c,d,x);
        __m128 value=tp_adv_lerp(top,bot,y);
        __m128 gain=factor;
        if(variant){
            __m128 weights=vel;
            if(variant==2)weights=tp_adv_mul(tp_adv_mul(tp_adv_mul(a,b),c),d);
            gain=tp_adv_mul(weights,factor);
            gain=_mm_shuffle_ps(gain,gain,0xaa);
        }
        __m128 out=tp_adv_mul(value,gain);
        __m128i zero=_mm_cmpeq_epi32(tp_adv_abs(out),_mm_setzero_si128());
        u128 v;
        _mm_storeu_si128((__m128i*)&v,_mm_andnot_si128(zero,_mm_castps_si128(out)));
#ifdef TP_GRID_LOW
        tp_grid_mark(dst+off);
#endif
        tp_store(ls,dst+off,v);
    }
    return off;
}
