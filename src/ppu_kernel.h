#pragma once
#ifndef TP_VECTOR_INLINE
#define TP_VECTOR_INLINE
#endif
// Four guest fp32 lanes. Build without fast-math. Keep the scalar path for
// nonfinite inputs, unusual host rounding modes or host flushing of denormals.
#include <immintrin.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "ppu_vmx.h"
namespace tp_vector {
enum Op {Add,Sub,Madd,Nmsub};
static const bool reference=std::getenv("TP_PPU_REFERENCE")!=nullptr;
static const bool verify=std::getenv("TP_PPU_CHECK")!=nullptr;
static inline __m128i swap32(__m128i b){
    return _mm_shuffle_epi8(b,_mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12));
}
static inline __m128i load(const void *a){return swap32(_mm_loadu_si128((const __m128i*)a));}
static inline __m128i flush(__m128i x){
    const auto mask=_mm_cmpeq_epi32(_mm_and_si128(x,_mm_set1_epi32(0x7f800000)),_mm_setzero_si128());
    return _mm_andnot_si128(_mm_and_si128(mask,_mm_set1_epi32(0x007fffff)),x);
}
template<Op op> static void scalar(void *d,const void *a,const void *b,const void *c,unsigned vscr){
    if constexpr(op==Add)vmx_vaddfp(d,a,b,vscr);
    if constexpr(op==Sub)vmx_vsubfp(d,a,b,vscr);
    if constexpr(op==Madd)vmx_vmaddfp(d,a,b,c,vscr);
    if constexpr(op==Nmsub)vmx_vnmsubfp(d,a,b,c,vscr);
}
// Keep the reference buffer, comparison and logging off the arithmetic path.
// Check before the destination store since it may alias any input.
template<Op op> static __declspec(noinline) void verify_result(
        __m128i value,const void *a,const void *b,const void *c,unsigned vscr){
    alignas(16) unsigned char ref[16];
    scalar<op>(ref,a,b,c,vscr);
    if(std::memcmp(ref,&value,16)){
        std::fprintf(stderr,"[tp-ppu-fail] op=%d vscr=%x\n",int(op),vscr);
        std::abort();
    }
    static thread_local unsigned long long n;
    ++n;
    if((n&(n-1))==0)std::fprintf(stderr,"[tp-ppu-check] op=%d vectors=%llu\n",int(op),n);
}
template<Op op> __attribute__((target("fma,ssse3,sse4.1"))) TP_VECTOR_INLINE
static void run(void *d,const void *a,const void *b,const void *c,unsigned vscr){
    if(reference || (_mm_getcsr()&0xe040u)){scalar<op>(d,a,b,c,vscr);return;}
    __m128i x=load(a),y=load(b),z=_mm_setzero_si128();
    if constexpr(op>=Madd)z=load(c);
    const auto mask=_mm_set1_epi32(0x7fffffff);
    auto peak=_mm_max_epi32(_mm_and_si128(x,mask),_mm_and_si128(y,mask));
    if constexpr(op>=Madd)peak=_mm_max_epi32(peak,_mm_and_si128(z,mask));
    if(_mm_movemask_epi8(_mm_cmpgt_epi32(peak,_mm_set1_epi32(0x7f7fffff)))){
        scalar<op>(d,a,b,c,vscr);
        return;
    }
    if(vscr&VMX_NJ){x=flush(x);y=flush(y);z=flush(z);}
    auto X=_mm_castsi128_ps(x),Y=_mm_castsi128_ps(y),Z=_mm_castsi128_ps(z);
    __m128 out;
    if constexpr(op==Add)out=_mm_add_ps(X,Y);
    if constexpr(op==Sub)out=_mm_sub_ps(X,Y);
    if constexpr(op==Madd)out=_mm_fmadd_ps(X,Z,Y);
    // The reference negates AFTER the fused operation, including exact zero.
    if constexpr(op==Nmsub)out=_mm_xor_ps(_mm_fmsub_ps(X,Z,Y),_mm_set1_ps(-0.f));
    auto result=_mm_castps_si128(out);
    if(vscr&VMX_NJ)result=flush(result);
    result=swap32(result);
    if(verify)verify_result<op>(result,a,b,c,vscr);
    _mm_storeu_si128((__m128i*)d,result);
}
}

