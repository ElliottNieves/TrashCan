#pragma once
#include <immintrin.h>
#include <stdint.h>
#include <string.h>

/* Compare the complete source span, including gutters, faces and levels.
 * Only equality matters. A nonzero difference in any lane survives the OR.
 * Keep the independent second read at publication on the original path.
 * Call only when PF_AVX2_INSTRUCTIONS_AVAILABLE has been confirmed. */
__attribute__((target("avx2")))
static int tp_texture_equal_avx2(const uint8_t *a,const uint8_t *b,uint32_t n){
    while(n>=512){
        __m256i x=_mm256_setzero_si256(),y=_mm256_setzero_si256();
        for(unsigned i=0;i<512;i+=64){
            __m256i l0=_mm256_loadu_si256((const __m256i_u*)(a+i));
            __m256i r0=_mm256_loadu_si256((const __m256i_u*)(b+i));
            __m256i l1=_mm256_loadu_si256((const __m256i_u*)(a+i+32));
            __m256i r1=_mm256_loadu_si256((const __m256i_u*)(b+i+32));
            x=_mm256_or_si256(x,_mm256_xor_si256(l0,r0));
            y=_mm256_or_si256(y,_mm256_xor_si256(l1,r1));
        }
        x=_mm256_or_si256(x,y);
        if(!_mm256_testz_si256(x,x))return 0;
        n-=512;
        a+=512;
        b+=512;
    }
    return !n || !memcmp(a,b,n);
}
