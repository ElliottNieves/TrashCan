#pragma once
#include <tmmintrin.h>

// A lane compares against two thresholds. Each true comparison contributes
// all ones to a wrapping halfword sum. Apply the enable mask, then the
// original modular addition or subtraction. Keep all three output registers.
namespace tp_half {
static inline __m128i flip(__m128i v){
    return _mm_shuffle_epi8(v,_mm_setr_epi8(1,0,3,2,5,4,7,6,9,8,11,10,13,12,15,14));
}
static inline __m128i read(const void *p){
    return flip(_mm_loadu_si128(static_cast<const __m128i_u*>(p)));
}
template<bool Subtract>
static inline void adjust(void *values,void *mask,void *second,const void *lo,const void *hi,const void *enable){
    const auto x=read(values);
    const auto bias=_mm_set1_epi16(-32768);
    const auto u=_mm_xor_si128(x,bias);
    const auto a=_mm_cmpgt_epi16(u,_mm_xor_si128(read(lo),bias));
    const auto b=_mm_cmpgt_epi16(u,_mm_xor_si128(read(hi),bias));
    const auto delta=_mm_and_si128(read(enable),_mm_add_epi16(a,b));
    const auto result=Subtract?_mm_sub_epi16(x,delta):_mm_add_epi16(x,delta);
    _mm_storeu_si128(static_cast<__m128i_u*>(mask),flip(delta));
    _mm_storeu_si128(static_cast<__m128i_u*>(second),b);
    _mm_storeu_si128(static_cast<__m128i_u*>(values),flip(result));
}
}
