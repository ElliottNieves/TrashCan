#pragma once
#include <immintrin.h>
#include <stdint.h>
#include <string.h>

// Check all stored bits, including signs of zero, without any FP conversions.
static inline __m128i tp_row_union(const uint8_t *p,unsigned cells){
    unsigned i=0;
#if defined(__AVX2__) && !defined(TP_SSE_GRID)
    __m256i acc=_mm256_setzero_si256();
    for(;i+1<cells;i+=2)
        acc=_mm256_or_si256(acc,_mm256_loadu_si256((const __m256i*)(p+16*i)));
    __m128i bits=_mm_or_si128(_mm256_castsi256_si128(acc),_mm256_extracti128_si256(acc,1));
#else
    __m128i bits=_mm_setzero_si128();
#endif
    for(;i<cells;++i)
        bits=_mm_or_si128(bits,_mm_loadu_si128((const __m128i*)(p+16*i)));
    return bits;
}
static inline int tp_row_clear_bits(const uint8_t *p,unsigned cells){
    __m128i bits=tp_row_union(p,cells);
    return _mm_testz_si128(bits,bits);
}

// The third word in each cell is a big-endian weight. Compare every bit
// against 1.0, including the halo cells required by each caller.
static inline int tp_grid_unit_weights(const uint8_t *p,unsigned cells){
    const __m128i one=_mm_set1_epi32(0x803f);
    __m128i diff=_mm_setzero_si128();
    for(unsigned j=0;j<cells;j++){
        __m128i v=_mm_loadu_si128((const __m128i_u*)(p+j*16));
        diff=_mm_or_si128(diff,_mm_xor_si128(v,one));
    }
    return _mm_extract_epi32(diff,2)==0;
}

// Only for the checked 255-cell prefix with private local storage.
// With |vx|,|vy| <= 3/8 and the fixed multiplier (-2.304), both coordinates
// are in (9,11) after adding ten. Each cell can read only [i-1,i+1] on
// rows -1, 0 and +1. Reject wrapped ranges and any input/output alias.
// All four words of every tap must be positive zero. Every interpolation
// and the final multiplication by a bounded gain must then produce +0.
static inline int tp_blank_row(uint8_t *ls,unsigned base,unsigned dst,unsigned velocity){
    enum { pitch=276, cells=255, bytes=16*cells, ls_bytes=0x40000,
           left=16*(pitch+1), right=16*(pitch+cells+1) };
    if(((base|dst|velocity)&15) || base<left || base>ls_bytes-right ||
       velocity>ls_bytes-bytes || dst>ls_bytes-bytes ||
       (dst<base+right && base-left<dst+bytes) ||
       (dst<velocity+bytes && velocity<dst+bytes))return 0;
    const __m128i_u *src=(const __m128i_u *)(ls+base-left);
    const __m128i first=_mm_loadu_si128((const __m128i_u *)(ls+base));
    if(!_mm_testz_si128(first,first))return 0;
    // Check the full interval between the first and last possible taps,
    // including the unused columns between the three rows.
    const unsigned span=(left+right)/16;
    unsigned j=0;
    for(;j+4<=span;j+=4){
        __m128i a=_mm_or_si128(_mm_loadu_si128(src+j),_mm_loadu_si128(src+j+1));
        __m128i b=_mm_or_si128(_mm_loadu_si128(src+j+2),_mm_loadu_si128(src+j+3));
        __m128i v=_mm_or_si128(a,b);
        if(!_mm_testz_si128(v,v))return 0;
    }
    for(;j<span;j++){
        __m128i v=_mm_loadu_si128(src+j);
        if(!_mm_testz_si128(v,v))return 0;
    }
    // Keep all velocity components in the original fast arithmetic domain.
    __m128i largest=_mm_setzero_si128();
    for(j=0;j<bytes;j+=16){
        __m128i raw=_mm_loadu_si128((const __m128i_u *)(ls+velocity+j));
        __m128i mag=_mm_and_si128(tp_swap(raw),_mm_set1_epi32(0x7fffffff));
        largest=_mm_max_epi32(largest,mag);
    }
    const __m128i bounds=_mm_setr_epi32(0x3ec00000,0x3ec00000,0x49800000,0x49800000);
    const __m128i large=_mm_cmpgt_epi32(largest,bounds);
    if(!_mm_testz_si128(large,large))return 0;
    memset(ls+dst,0,bytes);
    return 1;
}
