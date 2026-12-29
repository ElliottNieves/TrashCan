#pragma once
/* Only included by havok_codegen.py's two reviewed SPU images. Neither
 * channel operations nor reads/writes of the local store can occur within
 * the temporary rounding scope. Keep references on the same thread. */
#include "grid_math.h"
#include "worker_math.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TP_HAVOK_IMAGE
#include "havok_sample.h"
#endif

typedef void (*tp_havok_fn)(u128 *);
static __declspec(thread) int tp_havok_mode = -1;
static __declspec(thread) unsigned long long tp_havok_checks;

/* Delay the commit of every destination GPR until we know that all
 * arithmetic results were in the ordinary SPU range. Exponent-255 inputs
 * produce either NaN or infinity on x86. Overflow at RZ instead produces
 * max finite. A result of that magnitude or larger reruns the original
 * block on untouched GPRs. Include results even if later overwritten. */
static __inline __attribute__((always_inline))
u128 tp_havok_value(__m128 r,__m128i *peak) {
    __m128i bits=_mm_castps_si128(r);
    __m128i mag=_mm_and_si128(bits,_mm_set1_epi32(0x7fffffff));
    *peak=_mm_max_epi32(*peak,mag);
    u128 result;
    _mm_storeu_si128((__m128i_u*)&result,_mm_andnot_si128(
        _mm_cmpeq_epi32(mag,_mm_setzero_si128()),bits));
    return result;
}
#ifdef TP_SSE_GRID
#define TP_HK_OP2(name,fn) static inline u128 tp_havok_##name(__m128i *peak,u128 a,u128 b){ \
    return tp_havok_value(fn(tp_ps(a),tp_ps(b)),peak); }
TP_HK_OP2(fa,tp_sse_add)
TP_HK_OP2(fs,tp_sse_sub)
TP_HK_OP2(fm,tp_sse_mul)
#undef TP_HK_OP2
static inline u128 tp_havok_fma(__m128i *peak,u128 a,u128 b,u128 c){
    return tp_havok_value(tp_sse_madd(tp_ps(a),tp_ps(b),tp_ps(c)),peak);
}
static inline u128 tp_havok_fms(__m128i *peak,u128 a,u128 b,u128 c){
    return tp_havok_value(tp_sse_madd(tp_ps(a),tp_ps(b),_mm_xor_ps(tp_ps(c),_mm_set1_ps(-0.f))),peak);
}
static inline u128 tp_havok_fnms(__m128i *peak,u128 a,u128 b,u128 c){
    return tp_havok_value(tp_sse_madd(_mm_xor_ps(tp_ps(a),_mm_set1_ps(-0.f)),tp_ps(b),tp_ps(c)),peak);
}
#else
#define TP_HK_BINARY(name,ins) \
static __inline __attribute__((always_inline)) \
u128 tp_havok_##name(__m128i *peak,u128 a,u128 b) { \
    __m128 r; __asm__ volatile(ins " %2,%1,%0":"=x"(r):"x"(tp_ps(a)),"x"(tp_ps(b))); \
    return tp_havok_value(r,peak); }
#define TP_HK_TERNARY(name,ins) \
static __inline __attribute__((always_inline)) \
u128 tp_havok_##name(__m128i *peak,u128 a,u128 b,u128 c) { \
    __m128 r=tp_ps(c); __asm__ volatile(ins " %2,%1,%0":"+x"(r):"x"(tp_ps(a)),"x"(tp_ps(b))); \
    return tp_havok_value(r,peak); }
TP_HK_BINARY(fa,"vaddps")
TP_HK_BINARY(fs,"vsubps")
TP_HK_BINARY(fm,"vmulps")
TP_HK_TERNARY(fma,"vfmadd231ps")
TP_HK_TERNARY(fms,"vfmsub231ps")
TP_HK_TERNARY(fnms,"vfnmadd231ps")
#undef TP_HK_BINARY
#undef TP_HK_TERNARY
#endif
static __inline __attribute__((always_inline))
int tp_havok_special(__m128i peak) {
    return _mm_movemask_ps(_mm_castsi128_ps(
        _mm_cmpgt_epi32(peak,_mm_set1_epi32(0x7f7ffffe))));
}

static __declspec(noinline) int tp_havok_init(void) {
    const char *v=getenv("TP_HAVOK_RZ");
    int mode=v && !strcmp(v,"1") ? 1 : v && !strcmp(v,"2") ? 2 : 0;
    tp_havok_mode=mode;
#ifdef TP_HAVOK_IMAGE
    if(mode==2)tp_havok_sample_init();
#endif
    return mode;
}

/* A checked block writes only to a private copy. Keep the real SPU
 * register file on the exact original path, including on a mismatch. */
static __declspec(noinline) void tp_havok_check(u128 *g,tp_havok_fn ref,
                                               tp_havok_fn fast,const char *name) {
#ifdef TP_HAVOK_IMAGE
    if(tp_havok_countdown && !--tp_havok_countdown)tp_havok_sample(g,name);
#endif
    u128 copy[128];
    memcpy(copy,g,sizeof copy);
    unsigned csr=_mm_getcsr();
    fast(copy);
    unsigned after=_mm_getcsr();
    if(after!=csr)_mm_setcsr(csr);
    ref(g);
    if(after!=csr || memcmp(g,copy,sizeof copy)) {
        unsigned i=0;
        while(i<128 && !memcmp(g+i,copy+i,sizeof *g))++i;
        fprintf(stderr,"[tp-havok-rz] mismatch block=%s first_gpr=%u mxcsr=%04x->%04x\n",
                name,i,csr,after);
        tp_havok_mode=0;
    } else {
        unsigned long long n=++tp_havok_checks;
        if(!(n & (n-1)))
            fprintf(stderr,"[tp-havok-rz] matched=%llu on this thread block=%s\n",n,name);
    }
}

static __inline __attribute__((always_inline))
void tp_havok_run(u128 *g,tp_havok_fn ref,tp_havok_fn fast,const char *name) {
    int mode=tp_havok_mode;
    if(__builtin_expect(mode<0,0))mode=tp_havok_init();
    if(mode==1)fast(g);
    else if(mode==2)tp_havok_check(g,ref,fast,name);
    else ref(g);
}
