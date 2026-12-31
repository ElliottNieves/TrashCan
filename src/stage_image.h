#pragma once
#include <immintrin.h>
#include <stdint.h>
#include <string.h>
typedef struct {uint64_t id,valid; uint8_t data[81408];} tp_worker_cache;

// Source bytes must be identical to the worker whose dispatch was resolved.
// Materialize the very bytes that were compared in the unpublished slot.
// Keep the fallback on one pass too. The four independent accumulators
// cover all 1,272 cache lines, including any mismatch in the last line.
__attribute__((target("sse4.1")))
static inline int tp_sse_image(uint8_t *dst,const uint8_t *src,const uint8_t *cached){
    __m128i diff[4]={0};
    for(unsigned i=0;i<81408;i+=64){
        for(unsigned j=0;j<4;j++){
            unsigned k=i+16*j;
            __m128i a=_mm_loadu_si128((const __m128i_u*)(src+k));
            __m128i b=_mm_loadu_si128((const __m128i_u*)(cached+k));
            diff[j]=_mm_or_si128(diff[j],_mm_xor_si128(a,b));
            _mm_storeu_si128((__m128i_u*)(dst+k),a);
        }
    }
    __m128i x=_mm_or_si128(_mm_or_si128(diff[0],diff[1]),_mm_or_si128(diff[2],diff[3]));
    return _mm_testz_si128(x,x);
}
#if defined(TP_SSE_STORE)
#define tp_stage_equal tp_sse_image
#else
__attribute__((target("avx2")))
static int tp_stage_equal(uint8_t *dst,const uint8_t *src,const uint8_t *cached){
    __m256i diff[4]={0};
    for(unsigned i=0;i<81408;i+=128){
        for(unsigned j=0;j<4;j++){
            unsigned k=i+32*j;
            __m256i a=_mm256_loadu_si256((const __m256i_u*)(src+k));
            __m256i b=_mm256_loadu_si256((const __m256i_u*)(cached+k));
            diff[j]=_mm256_or_si256(diff[j],_mm256_xor_si256(a,b));
            _mm256_storeu_si256((__m256i_u*)(dst+k),a);
        }
    }
    __m256i x=_mm256_or_si256(_mm256_or_si256(diff[0],diff[1]),_mm256_or_si256(diff[2],diff[3]));
    return _mm256_testz_si256(x,x);
}
#endif
