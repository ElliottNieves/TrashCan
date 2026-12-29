#pragma once
// Include after spu_helpers.h. Only used in straight-line grid arithmetic.
// SPU single-precision operations truncate, flush denormals and return +0.
// MXCSR is thread-local. Save the entire register (including sticky flags).
#include <immintrin.h>
extern __declspec(thread) int tp_private_job;
extern __declspec(thread) int tp_edge_simd;
// Only used inside a private loop when the two LS diagnostic gates are off.
static inline __m128i tp_swap(__m128i v) {
    return _mm_shuffle_epi8(v,_mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12));
}
static inline u128 tp_load(const uint8_t *ls,uint32_t a) {
    u128 v;
    _mm_storeu_si128((__m128i*)&v,tp_swap(_mm_loadu_si128((const __m128i*)(ls+(a&0x3fff0u)))));
    return v;
}
static inline void tp_store(uint8_t *ls,uint32_t a,u128 v) {
    _mm_storeu_si128((__m128i*)(ls+(a&0x3fff0u)),tp_swap(_mm_loadu_si128((const __m128i*)&v)));
}
static inline unsigned tp_begin_rz(void) {
    unsigned prev=_mm_getcsr();
    _mm_setcsr(0xffc0u);
    return prev;
}
static inline __m128 tp_ps(u128 a) {return _mm_loadu_ps((const float*)a._u32);}
#ifdef TP_SERIAL_NUMERIC
#include <stdio.h>
#include <stdlib.h>
// Only the 0x664d80 image. It retains its original scheduling, memory
// accesses, DMA, and channel operations. Sample individual vector results
// directly, since re-running jobs with external effects would be unsafe.
static __declspec(thread) int tp_serial_mode=-1;
static __declspec(thread) unsigned tp_interval;
static __declspec(thread) unsigned tp_check_in;
static inline int tp_serial_enabled(void) {
    if(__builtin_expect(tp_serial_mode<0,0)) {
        const char *lanes=getenv("TP_JOB_LANES"), *interval=getenv("TP_COMPARE_LISTS");
        tp_serial_mode=lanes && atoi(lanes)>1 && !getenv("TP_SERIAL_REFERENCE");
        tp_interval=interval?(unsigned)atoi(interval):0;
        tp_check_in=1;
    }
    return tp_serial_mode;
}
static __declspec(noinline) u128 tp_serial_check(u128 out,u128 a,u128 b,u128 c,int op) {
    static __declspec(thread) unsigned long long passed;
    tp_check_in=tp_interval;
    u128 ref=op==0?spu_fa(a,b):op==1?spu_fs(a,b):op==2?spu_fm(a,b):
        op==3?spu_fma(a,b,c):op==4?spu_fms(a,b,c):spu_fnms(a,b,c);
    if(memcmp(&ref,&out,sizeof(out))) {
        fprintf(stderr,"[grid] mismatch in 664d80 arithmetic op=%d\n",op);
        tp_serial_mode=0;
        return ref;
    }
    ++passed;
    if((passed&(passed-1))==0)
        fprintf(stderr,"[serial-compare] bin=664d80 vectors=%llu on this thread\n",passed);
    return out;
}
#endif
static __declspec(noinline) u128 tp_extended(u128 out,u128 a,u128 b,u128 c,int op,int special) {
    for(int i=0;i<4;i++) if(special&(1<<i)) {
        uint32_t x=a._u32[i],y=b._u32[i],z=c._u32[i];
        out._u32[i]=op==0?spu__fa_lane(x,y):
            op==1?spu__fa_lane(x,y^0x80000000u):
            op==2?spu__fm_lane(x,y):
            spu__fma_lane(x,y,z,op==5?0x80000000u:0,op==4?0x80000000u:0);
    }
    return out;
}
static inline __attribute__((always_inline)) u128 tp_round(__m128 r,u128 a,u128 b,u128 c,int op) {
    __m128i bits=_mm_castps_si128(r);
    __m128i mag=_mm_and_si128(bits,_mm_set1_epi32(0x7fffffff));
    // x86 saturates overflow to max finite at RZ. On the SPU the top
    // exponent is usable. Extended inputs yield infinity or NaN on x86.
    // Re-evaluate those lanes using the exact integer reference.
    int special=_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(mag,_mm_set1_epi32(0x7f7ffffe))));
    u128 out;
    _mm_storeu_si128((__m128i*)&out,_mm_andnot_si128(_mm_cmpeq_epi32(mag,_mm_setzero_si128()),bits));
    if(__builtin_expect(special!=0,0))out=tp_extended(out,a,b,c,op,special);
#ifdef TP_SERIAL_NUMERIC
    if(__builtin_expect(tp_interval && !--tp_check_in,0))return tp_serial_check(out,a,b,c,op);
#endif
    return out;
}
#ifdef TP_SSE_GRID
#include "grid_sse.h"
#else
// Volatile arithmetic prevents folding a constant with the compiler's
// default rounding or moving an instruction outside the MXCSR scope.
#define TP_BINARY(name,ins,op) static inline u128 tp_##name(u128 a,u128 b) { \
    __m128 r; __asm__ volatile(ins " %2,%1,%0":"=x"(r):"x"(tp_ps(a)),"x"(tp_ps(b))); \
    return tp_round(r,a,b,a,op); }
#define TP_TERNARY(name,ins,op) static inline u128 tp_##name(u128 a,u128 b,u128 c) { \
    __m128 r=tp_ps(c); __asm__ volatile(ins " %2,%1,%0":"+x"(r):"x"(tp_ps(a)),"x"(tp_ps(b))); \
    return tp_round(r,a,b,c,op); }
TP_BINARY(fa,"vaddps",0)
TP_BINARY(fs,"vsubps",1)
TP_BINARY(fm,"vmulps",2)
TP_TERNARY(fma,"vfmadd231ps",3)
TP_TERNARY(fms,"vfmsub231ps",4)
TP_TERNARY(fnms,"vfnmadd231ps",5)
#undef TP_BINARY
#undef TP_TERNARY
#endif
