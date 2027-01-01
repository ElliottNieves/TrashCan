#pragma once
// Each word in a host u128 is stored little endian. Adjust just the
// selector's low two bits instead of reversing all three operands and
// the result. PSHUFB zeros negative selectors in both data streams.
static inline u128 tp_shuffle(u128 a,u128 b,u128 c) {
    __m128i control=_mm_loadu_si128((const __m128i_u*)&c);
    __m128i idx=_mm_xor_si128(control,_mm_set1_epi8(3));
    __m128i left=_mm_shuffle_epi8(_mm_loadu_si128((const __m128i_u*)&a),idx);
    __m128i right=_mm_shuffle_epi8(_mm_loadu_si128((const __m128i_u*)&b),idx);
    // Selector bit 4 becomes bit 7 of each byte.
    __m128i data=_mm_blendv_epi8(left,right,_mm_slli_epi16(control,3));
    __m128i group=_mm_and_si128(_mm_srli_epi16(control,5),_mm_set1_epi8(7));
    __m128i constant=_mm_shuffle_epi8(_mm_setr_epi8(0,0,0,0,0,0,-1,-128,0,0,0,0,0,0,0,0),group);
    u128 r;
    _mm_storeu_si128((__m128i_u*)&r,_mm_or_si128(data,constant));
    return r;
}
// GBH places the low bit of SPU halfword h at bit 7-h of word zero.
// Host halfwords within a word are swapped, so output bit i comes from
// the low byte at 2*((7-i)^1). The other 120 result bits must be zero.
static inline u128 tp_gather_halfword_bits(u128 a) {
    __m128i v=_mm_loadu_si128((const __m128i_u*)&a);
    __m128i order=_mm_setr_epi8(12,14,8,10,4,6,0,2,-1,-1,-1,-1,-1,-1,-1,-1);
    __m128i packed=_mm_shuffle_epi8(_mm_slli_epi16(v,7),order);
    u128 out;
    _mm_storeu_si128((__m128i_u*)&out,_mm_cvtsi32_si128(_mm_movemask_epi8(packed)));
    return out;
}
// Logical 128-bit shift in SPU word order, count 0..7. Carry the low
// bits of each word into the next word. A shift of 32 yields zero.
static inline u128 tp_shift_bits(u128 a,u128 b) {
    __m128i v=_mm_loadu_si128((const __m128i_u*)&a);
    int sh=(int)((0u-b._u32[0])&7u);
    __m128i carry=_mm_sll_epi32(_mm_slli_si128(v,4),_mm_cvtsi32_si128(32-sh));
    u128 out;
    _mm_storeu_si128((__m128i_u*)&out,_mm_or_si128(carry,_mm_srl_epi32(v,_mm_cvtsi32_si128(sh))));
    return out;
}
// Shift left four bits, most significant SPU word in host lane zero.
static inline u128 tp_shl4(u128 a) {
    __m128i v=_mm_loadu_si128((const __m128i_u*)&a);
    __m128i carry=_mm_srli_epi32(_mm_srli_si128(v,4),28);
    u128 out;
    _mm_storeu_si128((__m128i_u*)&out,_mm_or_si128(_mm_slli_epi32(v,4),carry));
    return out;
}
// Conversion inside tp_begin_rz only. CSFLT 155 is unscaled. For
// CUFLT 123 the scale is 2^-32. In lanes >= 2^31 the least significant
// bit is always outside the retained 24 bits. Halve first to fit signed
// conversion, then compensate with an exact power of two. Nonzero
// outputs are normal and both conversions round toward zero.
static inline __m128 tp_int_rz(__m128i v) {
    __m128 r;
#if defined(__AVX__)
    __asm__ volatile("vcvtdq2ps %1,%0":"=x"(r):"x"(v));
#else
    __asm__ volatile("cvtdq2ps %1,%0":"=x"(r):"x"(v));
#endif
    return r;
}
// Scoped only to tp_begin_rz with DAZ and masked FP exceptions. A power
// of two scales every representable in-range normal exactly. CVTT returns
// INT_MIN for signed overflow or NaN. Correct positive saturation using
// the original bits, including exponent 255 (extended on the SPU).
static inline u128 tp_scaled_int(u128 a,int i8) {
    __m128i x=_mm_loadu_si128((const __m128i_u*)&a);
    const int shift=173-i8; // verified cases 3 and 31
    __m128 scale=_mm_castsi128_ps(_mm_set1_epi32((127+shift)<<23));
    __m128i v=_mm_cvttps_epi32(_mm_mul_ps(_mm_castsi128_ps(x),scale));
    __m128i positive_over=_mm_cmpgt_epi32(x,_mm_set1_epi32(((158-shift)<<23)-1));
    u128 r;
    _mm_storeu_si128((__m128i_u*)&r,_mm_xor_si128(v,positive_over));
    return r;
}
static inline u128 tp_signed155(u128 a) {
    __m128i v;
    memcpy(&v,&a,16);
    __m128 f=tp_int_rz(v);
    u128 out;
    memcpy(&out,&f,16);
    return out;
}
// For values >= 2^31 the low bit is below the last retained bit.
// CUFLT 155 uses the same exact conversion as CUFLT 123, scaled by 2^32.
static inline u128 tp_unsigned_scaled(u128 a,int exponent) {
    __m128i v;
    memcpy(&v,&a,16);
    __m128i high=_mm_srli_epi32(v,31);
    __m128i scale=_mm_slli_epi32(_mm_add_epi32(high,_mm_set1_epi32(exponent)),23);
#if defined(__AVX2__)
    __m128i reduced=_mm_srlv_epi32(v,high);
#else
    __m128i reduced=_mm_blendv_epi8(v,_mm_srli_epi32(v,1),_mm_srai_epi32(v,31));
#endif
    __m128 f=_mm_mul_ps(tp_int_rz(reduced),_mm_castsi128_ps(scale));
    u128 out;
    memcpy(&out,&f,16);
    return out;
}
static inline u128 tp_unsigned123(u128 a) {return tp_unsigned_scaled(a,95);}
static inline u128 tp_unsigned155(u128 a) {return tp_unsigned_scaled(a,127);}

// In the packed position loop only, the inputs are CSFLT 155 (a signed
// integer) and CUFLT 123 (an unsigned fraction rounded down to <1).
// With tp_begin_rz active, any nonzero sum has magnitude in [2^-32,2^31].
// Only two positive zeros can produce zero. Keep the exact same add and
// optional comparison, without the extended-exponent and -0 checks.
static inline u128 tp_fixed_add(u128 integer,u128 fraction) {
    __m128 r;
#ifdef TP_SSE_GRID
    r=tp_sse_add(tp_ps(integer),tp_ps(fraction));
#else
    __asm__ volatile("vaddps %2,%1,%0":"=x"(r):"x"(tp_ps(integer)),"x"(tp_ps(fraction)));
#endif
    u128 out;
    memcpy(&out,&r,16);
#ifdef TP_SERIAL_NUMERIC
    if(__builtin_expect(tp_interval && !--tp_check_in,0))
        return tp_serial_check(out,integer,fraction,integer,0);
#endif
    return out;
}
