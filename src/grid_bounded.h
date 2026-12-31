#pragma once
#include "grid_blank.h"

// Call only after validating the three-row source and disjoint destination.
// Pressure ignores W, which is commonly 1.0. Allow only the bits of 1.0 in
// that lane so the whole input is still within the bounded path's domain.
static inline int tp_empty_stencil(const uint8_t *ls,unsigned src,int pressure){
    __m128i allowed=pressure?_mm_setr_epi32(0,0,0,0x803f):_mm_setzero_si128();
    __m128i first=_mm_loadu_si128((const __m128i_u*)(ls+src));
    if(!_mm_testc_si128(allowed,first))return 0;
    __m128i all=tp_row_union(ls+src-0x1020,0x3020/16);
    return _mm_testc_si128(allowed,all);
}
static inline void tp_clear_prefix(uint8_t *ls,unsigned dst,unsigned cells){
    // The caller checks the last address is below the high descriptor.
    tp_grid_mark(dst+(cells-1)*16);
    memset(ls+dst,0,cells*16);
}
// For the checked grid prefixes only. Every caller saves the host
// rounding state and enters the SPU truncation mode before arithmetic.
static inline int tp_grid_bounded(const uint8_t *first,unsigned bytes){
    // In big-endian storage the first byte holds the sign and the
    // high seven exponent bits. Reject 0x49 and above conservatively.
    if(bytes&31u)return 0;
#ifdef TP_SSE_GRID
    __m128i maximum=_mm_setzero_si128();
    for(unsigned i=0;i<bytes;i+=16){
        __m128i raw=_mm_loadu_si128((const __m128i_u *)(first+i));
        maximum=_mm_max_epu8(maximum,_mm_and_si128(raw,_mm_set1_epi32(0x7f)));
    }
    const __m128i bad=_mm_cmpgt_epi8(maximum,_mm_set1_epi8(0x48));
    return _mm_testz_si128(bad,bad);
#else
    __m256i maximum=_mm256_setzero_si256();
    for(unsigned i=0;i<bytes;i+=32){
        __m256i raw=_mm256_loadu_si256((const __m256i_u *)(first+i));
        maximum=_mm256_max_epu8(maximum,_mm256_and_si256(raw,_mm256_set1_epi32(0x7f)));
    }
    const __m256i bad=_mm256_cmpgt_epi8(maximum,_mm256_set1_epi8(0x48));
    return _mm256_testz_si256(bad,bad);
#endif
}

static inline int tp_stencil_bounded(const uint8_t *ls,unsigned src){
    return tp_grid_bounded(ls+src-0x1020,0x3020);
}

static inline __m128 tp_stencil_add_ps(__m128 a,__m128 b){
#ifdef TP_SSE_GRID
    return tp_sse_add(a,b);
#else
    __m128 result;
    __asm__ volatile("vaddps %2,%1,%0":"=x"(result):"x"(a),"x"(b));
    return result;
#endif
}

static inline __m128 tp_stencil_sub_ps(__m128 a,__m128 b){
#ifdef TP_SSE_GRID
    return tp_sse_sub(a,b);
#else
    __m128 result;
    __asm__ volatile("vsubps %2,%1,%0":"=x"(result):"x"(a),"x"(b));
    return result;
#endif
}

static inline __m128 tp_stencil_mul(__m128 x,__m128 weight){
#ifdef TP_SSE_GRID
    return tp_sse_mul(x,weight);
#else
    __m128 result;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(result):"x"(x),"x"(weight));
    return result;
#endif
}

static inline __m128 tp_stencil_madd(__m128 sum,__m128 xy,__m128 weight){
#ifdef TP_SSE_GRID
    return tp_sse_madd(xy,weight,sum);
#else
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(sum):"x"(xy),"x"(weight));
    return sum;
#endif
}

static inline __m128 tp_stencil_read(const uint8_t *p){
    return _mm_castsi128_ps(tp_swap(_mm_loadu_si128((const __m128i_u *)p)));
}

static inline void tp_stencil_write(uint8_t *p,__m128 value){
    __m128i bits=tp_swap(_mm_castps_si128(value));
    _mm_storeu_si128((__m128i_u *)p,_mm_blend_epi16(bits,_mm_setzero_si128(),0xc0));
}

static inline __m128 tp_grid_limit(__m128 v){
    v=_mm_max_ps(_mm_set1_ps(-9.f),_mm_min_ps(_mm_set1_ps(9.f),v));
    return _mm_andnot_ps(_mm_cmpeq_ps(v,_mm_setzero_ps()),v);
}
