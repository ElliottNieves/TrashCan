#pragma once
#include <immintrin.h>
#include <stdint.h>
#include <string.h>
typedef struct {uint64_t id,valid; uint8_t data[81408];} tp_worker_cache;

// Source bytes must be identical to the worker whose dispatch was resolved.
// Materialize the very bytes that were compared in the unpublished slot.
// 81,408 bytes are exactly 636 groups, including the final 128 bytes.
#if defined(TP_SSE_STORE)
static int tp_stage_equal(uint8_t *dst,const uint8_t *src,const uint8_t *cached){
    // Copy first. Only compare the materialized bytes in the private slot.
    memcpy(dst,src,81408);
    return memcmp(dst,cached,81408)==0;
}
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
