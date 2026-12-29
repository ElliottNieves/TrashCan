#pragma once
// Only inside tp_begin_rz(). Binary32 products are exact in binary64.
// Both the addition and narrowing truncate toward zero, so rounding twice
// in that same direction cannot cross a binary32 boundary. DAZ and FTZ
// remain active. tp_round still repairs extended exponents and signed zero.
// Explicit instructions keep rounding within the saved MXCSR scope.
#define TP_SSE_PAIR(name,op) static inline __m128 tp_sse_##name(__m128 a,__m128 b){ \
    __asm__ volatile(op " %1,%0":"+x"(a):"x"(b)); return a; }
TP_SSE_PAIR(add,"addps")
TP_SSE_PAIR(sub,"subps")
TP_SSE_PAIR(mul,"mulps")
#undef TP_SSE_PAIR
static inline __attribute__((always_inline)) __m128 tp_sse_two(__m128 a,__m128 b,__m128 c){
    __m128d x,y,z;
    __asm__ volatile("cvtps2pd %1,%0":"=x"(x):"x"(a));
    __asm__ volatile("cvtps2pd %1,%0":"=x"(y):"x"(b));
    __asm__ volatile("cvtps2pd %1,%0":"=x"(z):"x"(c));
    __asm__ volatile("mulpd %1,%0":"+x"(x):"x"(y));
    __asm__ volatile("addpd %1,%0":"+x"(x):"x"(z));
    __m128 r;
    __asm__ volatile("cvtpd2ps %1,%0":"=x"(r):"x"(x));
    return r;
}
static inline __attribute__((always_inline)) __m128 tp_sse_madd(__m128 a,__m128 b,__m128 c){
    __m128 lo=tp_sse_two(a,b,c);
    __m128 hi=tp_sse_two(_mm_movehl_ps(a,a),_mm_movehl_ps(b,b),_mm_movehl_ps(c,c));
    return _mm_movelh_ps(lo,hi);
}
static inline u128 tp_fa(u128 a,u128 b){return tp_round(tp_sse_add(tp_ps(a),tp_ps(b)),a,b,a,0);}
static inline u128 tp_fs(u128 a,u128 b){return tp_round(tp_sse_sub(tp_ps(a),tp_ps(b)),a,b,a,1);}
static inline u128 tp_fm(u128 a,u128 b){return tp_round(tp_sse_mul(tp_ps(a),tp_ps(b)),a,b,a,2);}
static inline u128 tp_fma(u128 a,u128 b,u128 c){
    return tp_round(tp_sse_madd(tp_ps(a),tp_ps(b),tp_ps(c)),a,b,c,3);
}
static inline u128 tp_fms(u128 a,u128 b,u128 c){
    return tp_round(tp_sse_madd(tp_ps(a),tp_ps(b),_mm_xor_ps(tp_ps(c),_mm_set1_ps(-0.f))),a,b,c,4);
}
static inline u128 tp_fnms(u128 a,u128 b,u128 c){
    return tp_round(tp_sse_madd(_mm_xor_ps(tp_ps(a),_mm_set1_ps(-0.f)),tp_ps(b),tp_ps(c)),a,b,c,5);
}
