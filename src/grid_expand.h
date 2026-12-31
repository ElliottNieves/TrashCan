#pragma once
#include <stdlib.h>

// 663f00 expands two sets of packed 16-bit values, not IEEE conversion.
// Exponent zero becomes signed zero, exponent 31 becomes signed infinity
// even for a nonzero mantissa. All other exponents shift by 112.
#ifdef TP_SSE_GRID
static inline __m128i tp_expand_words(__m128i words){
    const __m128i mag=_mm_and_si128(words,_mm_set1_epi32(0x7fff));
    const __m128i sign=_mm_slli_epi32(_mm_and_si128(words,_mm_set1_epi32(0x8000)),16);
    __m128i normal=_mm_add_epi32(_mm_slli_epi32(mag,13),_mm_set1_epi32(0x38000000));
    normal=_mm_and_si128(normal,_mm_cmpgt_epi32(mag,_mm_set1_epi32(0x03ff)));
    __m128i v=_mm_blendv_epi8(normal,_mm_set1_epi32(0x7f800000),
                              _mm_cmpgt_epi32(mag,_mm_set1_epi32(0x7bff)));
    return _mm_or_si128(v,sign);
}

#else
static inline __m256i tp_expand_words(__m256i words){
    const __m256i mag=_mm256_and_si256(words,_mm256_set1_epi32(0x7fff));
    const __m256i sign=_mm256_slli_epi32(_mm256_and_si256(words,_mm256_set1_epi32(0x8000)),16);
    __m256i normal=_mm256_add_epi32(_mm256_slli_epi32(mag,13),_mm256_set1_epi32(0x38000000));
    normal=_mm256_and_si256(normal,_mm256_cmpgt_epi32(mag,_mm256_set1_epi32(0x03ff)));
    __m256i v=_mm256_blendv_epi8(normal,_mm256_set1_epi32(0x7f800000),
                                 _mm256_cmpgt_epi32(mag,_mm256_set1_epi32(0x7bff)));
    return _mm256_or_si256(v,sign);
}
#endif

// Both operands of each shufb are identical. Input bytes are already
// in guest order, so PSHUFB can consume the low nibble directly. For
// selectors with bit 7 set it yields zero. Get their replacement bytes
// once from the original helper, including the 0xff and 0x80 cases.
typedef struct {__m128i index,fill;} tp_expand_mask;
static inline tp_expand_mask tp_expand_prepare(u128 selector){
    u128 fill=spu_shufb(spu_zero(),spu_zero(),selector);
    tp_expand_mask m={_mm_loadu_si128((const __m128i_u*)&selector),
                      _mm_loadu_si128((const __m128i_u*)&fill)};
    return m;
}
#ifdef TP_SSE_GRID
static inline void tp_expand_write(uint8_t *to,__m128i raw,tp_expand_mask m){
    __m128i bits=_mm_or_si128(_mm_shuffle_epi8(raw,m.index),m.fill);
    _mm_storeu_si128((__m128i_u*)to,tp_swap(tp_expand_words(bits)));
}

#else
static inline void tp_expand_pair(uint8_t *to,__m128i raw,__m256i index,__m256i fill){
    __m256i bits=_mm256_or_si256(_mm256_shuffle_epi8(_mm256_broadcastsi128_si256(raw),index),fill);
    __m256i bytes=_mm256_broadcastsi128_si256(_mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12));
    _mm256_storeu_si256((__m256i_u*)to,_mm256_shuffle_epi8(tp_expand_words(bits),bytes));
}
#endif

static inline int tp_grid_expand(uint8_t *ls,unsigned dst,unsigned count,unsigned a,unsigned b,unsigned table){
    static __declspec(thread) int enabled=-1;
    if(enabled<0)enabled=!getenv("TP_LEGACY_GRID_EXPAND");
    // The kernel reads 16 bytes at stride 32 for each stream. Reject
    // stores that might alter a subsequent load, including mask reloads.
    if(!enabled || count!=63 || ((dst|a|b)&15u) || dst>SPU_LS_SIZE-4096 ||
       a>SPU_LS_SIZE-2032 || b>SPU_LS_SIZE-2032 ||
       (dst<a+2032 && a<dst+4096) || (dst<b+2032 && b<dst+4096) ||
       (dst<table+32 && table<dst+4096))return 0;
    const tp_expand_mask m0=tp_expand_prepare(tp_load(ls,table));
    const tp_expand_mask m1=tp_expand_prepare(tp_load(ls,table+16));
#ifndef TP_SSE_GRID
    // The two halves select different words of the same input.
    __m256i index=_mm256_set_m128i(m1.index,m0.index),fill=_mm256_set_m128i(m1.fill,m0.fill);
#endif
    // One contiguous, non-wrapping 4032-byte prefix. Mark both edges
    // in case the last vectors land in the high descriptor block.
    tp_grid_mark(dst);
    tp_grid_mark(dst+4032-16);
    for(unsigned off=0;off<63*32;off+=32){
        __m128i x=_mm_loadu_si128((const __m128i_u*)(ls+a+off));
        __m128i y=_mm_loadu_si128((const __m128i_u*)(ls+b+off));
        uint8_t *to=ls+dst+2*off;
#ifdef TP_SSE_GRID
        tp_expand_write(to,x,m0);
        tp_expand_write(to+16,x,m1);
        tp_expand_write(to+32,y,m0);
        tp_expand_write(to+48,y,m1);
#else
        tp_expand_pair(to,x,index,fill);
        tp_expand_pair(to+32,y,index,fill);
#endif
    }
    // Leave the final iteration in lifted code to restore every GPR.
    return 1;
}
