#pragma once
#include <immintrin.h>
// Equality only. Called only for the validated length of this one image.
// 81,408 = 636 * 128, including the last 128 bytes. A single different
// bit anywhere survives the OR reduction, triggering the full fingerprint.
__attribute__((target("avx2")))
static int tp_same_worker_image(const uint8_t *a,const uint8_t *b) {
    __m256i d[4]={0};
    for(unsigned i=0;i<81408;i+=128) {
        for(unsigned j=0;j<4;j++) {
            __m256i u=_mm256_loadu_si256((const __m256i_u*)(a+i+32*j));
            __m256i v=_mm256_loadu_si256((const __m256i_u*)(b+i+32*j));
            d[j]=_mm256_or_si256(d[j],_mm256_xor_si256(u,v));
        }
    }
    __m256i x=_mm256_or_si256(_mm256_or_si256(d[0],d[1]),_mm256_or_si256(d[2],d[3]));
    return _mm256_testz_si256(x,x);
}
