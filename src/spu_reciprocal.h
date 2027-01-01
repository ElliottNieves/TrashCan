#pragma once
// SSE4.1 counterpart to ps3recomp's spu_frest_ref and spu_fi_ref in
// runtime/spu/spu_helpers.h. Include after the runtime helpers.
// Integer form of the SPU estimate and interpolation. Use the runtime
// table, including its exact handling of denormals and exponent 255.
static inline __attribute__((always_inline)) u128 tp_recip_estimate(u128 a) {
    __m128i bits=spu__xl(a);
    __m128i exponent=_mm_and_si128(_mm_srli_epi32(bits,23),_mm_set1_epi32(255));
    __m128i biased=_mm_max_epi32(_mm_sub_epi32(_mm_set1_epi32(253),exponent),_mm_setzero_si128());
    biased=_mm_blendv_epi8(biased,_mm_set1_epi32(255),_mm_cmpeq_epi32(exponent,_mm_setzero_si128()));
    u128 fraction;
    for(unsigned i=0;i<4;i++)fraction._u32[i]=spu_frest_fraction_lut[(a._u32[i]>>18)&31]&0x7fffff;
    __m128i sign=_mm_and_si128(bits,_mm_set1_epi32((int)0x80000000u));
    return spu__xs(_mm_or_si128(_mm_or_si128(sign,_mm_slli_epi32(biased,23)),spu__xl(fraction)));
}
static inline __attribute__((always_inline)) u128 tp_fraction_interpolate(u128 a,u128 estimate) {
    // The implicit one adds 2^32. The low 32 bits and borrow are enough
    // to choose a right shift of nine or eight bits before normalization.
    __m128i est=spu__xl(estimate);
    __m128i base=_mm_slli_epi32(_mm_srli_epi32(est,10),19);
    __m128i step=_mm_and_si128(est,_mm_set1_epi32(1023));
    __m128i product=_mm_mullo_epi32(step,_mm_and_si128(spu__xl(a),_mm_set1_epi32(0x7ffff)));
    __m128i normal=_mm_cmpeq_epi32(base,_mm_max_epu32(base,product));
    __m128i delta=_mm_sub_epi32(base,product);
    __m128i fraction=_mm_blendv_epi8(_mm_srli_epi32(delta,8),_mm_srli_epi32(delta,9),normal);
    __m128i exponent=_mm_and_si128(_mm_srli_epi32(est,23),_mm_set1_epi32(255));
    exponent=_mm_add_epi32(exponent,_mm_xor_si128(normal,_mm_set1_epi32(-1)));
    __m128i data=_mm_or_si128(_mm_and_si128(est,_mm_set1_epi32((int)0x80000000u)),
        _mm_or_si128(_mm_slli_epi32(exponent,23),_mm_and_si128(fraction,_mm_set1_epi32(0x7fffff))));
    return spu__xs(_mm_and_si128(_mm_cmpgt_epi32(exponent,_mm_setzero_si128()),data));
}
