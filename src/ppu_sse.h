#pragma once
#include "ppu_kernel.h"

namespace tp_vector {
// SSE4.1 implementation of vmx_fmaf's normal-range shortcut. This is PPU
// round-to-nearest, distinct from the SPU's truncating arithmetic. A float
// product is exact in double. If the rounded double is on a float midpoint,
// the second rounding can be ambiguous. Hand those vectors back intact.
static inline __m128d sse_product_sum(__m128 a,__m128 z,__m128 y){
    return _mm_add_pd(_mm_mul_pd(_mm_cvtps_pd(a),_mm_cvtps_pd(z)),_mm_cvtps_pd(y));
}
static inline bool sse_needs_reference(__m128d lo,__m128d hi){
    const auto l=_mm_castpd_ps(lo),h=_mm_castpd_ps(hi);
    const auto lower=_mm_castps_si128(_mm_shuffle_ps(l,h,_MM_SHUFFLE(2,0,2,0)));
    const auto upper=_mm_castps_si128(_mm_shuffle_ps(l,h,_MM_SHUFFLE(3,1,3,1)));
    const auto ties=_mm_cmpeq_epi32(_mm_and_si128(lower,_mm_set1_epi32(0x1fffffff)),
                                    _mm_set1_epi32(0x10000000));
    const auto magnitude=_mm_and_si128(upper,_mm_set1_epi32(0x7fffffff));
    const auto exp=_mm_srli_epi32(magnitude,20);
    // With finite float inputs an exact zero also survives both roundings.
    const auto zero=_mm_cmpeq_epi32(_mm_or_si128(lower,magnitude),_mm_setzero_si128());
    const auto small=_mm_cmpgt_epi32(_mm_set1_epi32(1023-126),exp);
    const auto large=_mm_cmpgt_epi32(exp,_mm_set1_epi32(1023+127));
    return _mm_movemask_epi8(_mm_or_si128(ties,_mm_or_si128(large,_mm_andnot_si128(zero,small))))!=0;
}
template<Op op> static inline void run_sse(void *d,const void *a,const void *b,const void *c,unsigned vscr){
    if(reference || (_mm_getcsr()&0xffc0u)!=0x1f80u){scalar<op>(d,a,b,c,vscr);return;}
    __m128i x=load(a),y=load(b),z=_mm_setzero_si128();
    if constexpr(op>=Madd)z=load(c);
    auto abs=[](__m128i v){return _mm_and_si128(v,_mm_set1_epi32(0x7fffffff));};
    auto peak=_mm_max_epi32(abs(x),abs(y));
    if constexpr(op>=Madd)peak=_mm_max_epi32(peak,abs(z));
    if(_mm_movemask_epi8(_mm_cmpgt_epi32(peak,_mm_set1_epi32(0x7f7fffff)))){
        scalar<op>(d,a,b,c,vscr);return;
    }
    if(vscr&VMX_NJ){x=flush(x);y=flush(y);z=flush(z);}
    const auto X=_mm_castsi128_ps(x),Z=_mm_castsi128_ps(z);
    auto Y=_mm_castsi128_ps(y);
    __m128 out;
    if constexpr(op==Add)out=_mm_add_ps(X,Y);
    if constexpr(op==Sub)out=_mm_sub_ps(X,Y);
    if constexpr(op>=Madd){
        if constexpr(op==Nmsub)Y=_mm_xor_ps(Y,_mm_set1_ps(-0.f));
        const auto lo=sse_product_sum(X,Z,Y);
        const auto hi=sse_product_sum(_mm_movehl_ps(X,X),_mm_movehl_ps(Z,Z),_mm_movehl_ps(Y,Y));
        if(sse_needs_reference(lo,hi)){scalar<op>(d,a,b,c,vscr);return;}
        out=_mm_movelh_ps(_mm_cvtpd_ps(lo),_mm_cvtpd_ps(hi));
        if constexpr(op==Nmsub)out=_mm_xor_ps(out,_mm_set1_ps(-0.f));
    }
    auto result=_mm_castps_si128(out);
    if(vscr&VMX_NJ)result=flush(result);
    result=swap32(result);
    if(verify)verify_result<op>(result,a,b,c,vscr);
    _mm_storeu_si128((__m128i*)d,result);
}
}
