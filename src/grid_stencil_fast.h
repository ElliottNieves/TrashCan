#pragma once
// Called only within the stencil's disjoint, non-wrapping row and
// round-toward-zero scope. Guard all three rows before the first write.
// |input| <= 2^20 keeps each product <= 2^40 and every sum < 2^44.
// No extended exponent is possible. A signed zero cannot affect a
// nonzero term in this sequence. Normalize zeros before storing X/Y.
// Z is the original unmodified word. The fourth word is always +0.
#include "grid_bounded.h"
static inline __m128 tp_stencil_accum(__m128 sum,__m128 a,__m128 b,int unit){
    // With exact unit weights the fused operation is a single addition.
    // This avoids two double-precision expansions per tap on SSE4.1.
    if(unit)return tp_stencil_add_ps(sum,_mm_movelh_ps(a,b));
    return tp_stencil_madd(sum,_mm_movelh_ps(a,b),_mm_shuffle_ps(a,b,0xaa));
}

#ifdef TP_SSE_GRID
static inline int tp_stencil_unit(const uint8_t *p){
    // The third word is big endian. Include all four neighbours at the
    // edges. A single different bit requires the ordinary weighted loop.
    uint32_t center;
    memcpy(&center,p+0x1020+8,sizeof center);
    if(center!=0x803f)return 0;
    const __m128i one=_mm_set1_epi32(0x803f);
    __m128i diff=_mm_setzero_si128();
    for(unsigned off=0;off<0x3020;off+=16){
        __m128i v=_mm_loadu_si128((const __m128i_u*)(p+off));
        diff=_mm_or_si128(diff,_mm_xor_si128(v,one));
    }
    return _mm_extract_epi32(diff,2)==0;
}
#endif

#ifndef TP_SSE_GRID
// Each 128-bit half processes two cells of the same parity.
static inline __m256 tp_stencil_pair_load(const uint8_t *p){
    const __m256i reverse=_mm256_setr_epi8(
        3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12,
        3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12);
    return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i_u *)p),reverse));
}
static inline __m256 tp_stencil_mul4(__m256 xy,__m256 w){
    __m256 result;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(result):"x"(xy),"x"(w));
    return result;
}
static inline __m256 tp_stencil_add4(__m256 sum,__m256 a,__m256 b){
    const __m256 xy=_mm256_shuffle_ps(a,b,0x44),zz=_mm256_shuffle_ps(a,b,0xaa);
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(sum):"x"(xy),"x"(zz));
    return sum;
}
static inline void tp_stencil_save4(uint8_t *ls,unsigned address,__m256 v){
    const __m256i reverse=_mm256_setr_epi8(
        3,2,1,0,7,6,5,4,11,10,9,8,-1,-1,-1,-1,
        3,2,1,0,7,6,5,4,11,10,9,8,-1,-1,-1,-1);
    tp_grid_mark(address);
    tp_grid_mark(address+16);
    _mm256_storeu_si256((__m256i_u *)(ls+address),_mm256_shuffle_epi8(_mm256_castps_si256(v),reverse));
}
static inline void tp_stencil_four(uint8_t *ls,unsigned src,unsigned dst,__m128 mul,__m128 scale){
    for(unsigned off=0;off<252*16;off+=64){
        const uint8_t *p=ls+src+off;
        __m256 a=tp_stencil_pair_load(p),b=tp_stencil_pair_load(p+32);
        __m256 v=tp_stencil_mul4(_mm256_shuffle_ps(a,b,0x44),_mm256_shuffle_ps(a,b,0xaa));
        v=tp_stencil_mul4(v,_mm256_broadcastss_ps(mul));
        __m256 mid=tp_stencil_pair_load(p+16);
        v=tp_stencil_add4(v,tp_stencil_pair_load(p-16),mid);
        v=tp_stencil_add4(v,mid,tp_stencil_pair_load(p+48));
        v=tp_stencil_add4(v,tp_stencil_pair_load(p-0x1020),tp_stencil_pair_load(p-0x1000));
        v=tp_stencil_add4(v,tp_stencil_pair_load(p+0x1020),tp_stencil_pair_load(p+0x1040));
        v=tp_stencil_mul4(v,_mm256_broadcastss_ps(scale));
        v=_mm256_max_ps(_mm256_set1_ps(-9.f),_mm256_min_ps(_mm256_set1_ps(9.f),v));
        v=_mm256_andnot_ps(_mm256_cmp_ps(v,_mm256_setzero_ps(),_CMP_EQ_OQ),v);
        tp_stencil_save4(ls,dst+off,_mm256_blend_ps(v,a,0x44));
        tp_stencil_save4(ls,dst+off+32,_mm256_blend_ps(_mm256_shuffle_ps(v,v,0xee),b,0x44));
    }
}
#endif

static inline __attribute__((always_inline)) void tp_stencil_fast(
        uint8_t *ls,unsigned src,unsigned dst,__m128 mul,__m128 scale,int unit){
    unsigned off=0;
#ifndef TP_SSE_GRID
    tp_stencil_four(ls,src,dst,mul,scale);
    off=252*16;
#endif
    for(;off<254*16;off+=32){
        const uint8_t *p=ls+src+off;
        __m128 a=tp_stencil_read(p),b=tp_stencil_read(p+16);
        __m128 v=_mm_movelh_ps(a,b);
        if(!unit)v=tp_stencil_mul(v,_mm_shuffle_ps(a,b,0xaa));
        v=tp_stencil_mul(v,mul);
        v=tp_stencil_accum(v,tp_stencil_read(p-16),a,unit);
        v=tp_stencil_accum(v,b,tp_stencil_read(p+32),unit);
        v=tp_stencil_accum(v,tp_stencil_read(p-0x1020),tp_stencil_read(p-0x1010),unit);
        v=tp_stencil_accum(v,tp_stencil_read(p+0x1020),tp_stencil_read(p+0x1030),unit);
        v=tp_stencil_mul(v,scale);
        v=tp_grid_limit(v);
        tp_grid_mark(dst+off);
        tp_stencil_write(ls+dst+off,_mm_blend_ps(v,a,4));
        tp_grid_mark(dst+off+16);
        tp_stencil_write(ls+dst+off+16,_mm_movehl_ps(b,v));
    }
}
