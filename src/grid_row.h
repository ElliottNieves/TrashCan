#pragma once
#ifndef TP_SSE_GRID
#include "grid_row_wide.h"
#endif
#ifndef TP_ROW_CONSTANT
#define TP_ROW_CONSTANT 0xc20
#endif
// Specialization of the lifted loop at LS 0x830 in job 0x662200.
// Four neighboring cells in word 0 or word 2, with the guest byte order
// reversed inside each word. The shuffles do not interpret FP bit patterns.
static inline u128 tp_column(const uint8_t *base, int lane) {
    __m128 a=_mm_castsi128_ps(_mm_loadu_si128((const __m128i*)(base)));
    __m128 b=_mm_castsi128_ps(_mm_loadu_si128((const __m128i*)(base+16)));
    __m128 c=_mm_castsi128_ps(_mm_loadu_si128((const __m128i*)(base+32)));
    __m128 d=_mm_castsi128_ps(_mm_loadu_si128((const __m128i*)(base+48)));
    __m128 p=_mm_shuffle_ps(a,b,0x88),q=_mm_shuffle_ps(c,d,0x88);
    __m128 v=lane==0?_mm_shuffle_ps(p,q,0x88):_mm_shuffle_ps(p,q,0xdd);
    u128 out;
    _mm_storeu_si128((__m128i*)&out,tp_swap(_mm_castps_si128(v)));
    return out;
}
static inline u128 tp_neighbor(const uint8_t *a,const uint8_t *b,u128 center,int delta) {
    u128 mask=spu_fcgt(spu_ilhu(0x3f00),tp_column(a+delta,2));
    return spu_selb(tp_column(b+delta,0),center,mask);
}
static inline int tp_row_prefix(uint8_t *ls,uint32_t a,uint32_t b,uint32_t dst,uint32_t sp,uint32_t count) {
    // No aliasing between the source windows and this row, no LS wrap.
    if(count!=255 || ((a|b|dst|sp)&15u) || dst>0x3f000 || dst<0x3000 ||
       a<0x1020 || b<0x1020 || a>dst-0x2020 || b>dst-0x2020 ||
       spu__dw_get(tp_load(ls,TP_ROW_CONSTANT),0)!=0x4050000000000000ULL) return 0;
#ifdef TP_GRID_LOW
    // Both row kernels store the same non-wrapping 252-vector prefix.
    if(dst+4032>TP_GRID_LOW)tp_grid_state=TP_FULL_RESET;
    else tp_grid_mark(dst+4032-16);
#endif
    const u128 k=spu_iohl(spu_ilhu(0xb8d1),0xb716);
    const u128 hi=spu_iohl(spu_ilhu(0x3ca3),0xd70a);
    const u128 lo=spu_iohl(spu_ilhu(0xbca3),0xd70a);
#ifdef TP_SSE_GRID
    unsigned old=tp_begin_rz(),start=0;
#else
    int wide=tp_row_wide_enabled();
    unsigned old=tp_begin_rz();
    unsigned start=wide?tp_row_wide(ls,a,b,dst):0;
#endif
    // Leave the last four iterations to the lifted code. They reconstruct
    // every live-out GPR, including the nonpreferred words and loop flags.
    for(unsigned i=start;i<252*16;i+=64) {
        const uint8_t *x=ls+a+i,*y=ls+b+i;
        u128 center=tp_column(y,0),z=tp_column(x,2);
        u128 sum=tp_fa(tp_neighbor(x,y,center,-16),tp_neighbor(x,y,center,16));
        sum=tp_fa(tp_neighbor(x,y,center,-0x1020),sum);
        sum=tp_fa(tp_neighbor(x,y,center, 0x1020),sum);
        u128 value=tp_fma(tp_column(x,0),k,sum);
        value=tp_fm(z,tp_fm(value,spu_ilhu(0x3e80)));
        value=spu_selb(value,lo,spu_fcgt(lo,value));
        value=spu_selb(value,hi,spu_fcgt(value,hi));
        // FESD, clear sign, multiply by 64.0, FRDS. For clamped SPU
        // singles this scale is exact, with zero preserved and no overflow.
        u128 mag=spu_andc(value,spu_ilhu(0x8000));
        u128 scaled=tp_fm(mag,spu_ilhu(0x4280));
        __m128 v0=tp_ps(value),v1=tp_ps(scaled),v2=tp_ps(z),v3=_mm_set1_ps(1.0f);
        _MM_TRANSPOSE4_PS(v0,v1,v2,v3);
        _mm_storeu_si128((__m128i*)(ls+dst+i),tp_swap(_mm_castps_si128(v0)));
        _mm_storeu_si128((__m128i*)(ls+dst+i+16),tp_swap(_mm_castps_si128(v1)));
        _mm_storeu_si128((__m128i*)(ls+dst+i+32),tp_swap(_mm_castps_si128(v2)));
        _mm_storeu_si128((__m128i*)(ls+dst+i+48),tp_swap(_mm_castps_si128(v3)));
    }
    _mm_setcsr(old);
#ifndef TP_SSE_GRID
    if(wide==2)tp_row_wide_record(start);
#endif
    return 1;
}
