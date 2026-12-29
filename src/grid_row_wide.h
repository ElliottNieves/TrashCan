#pragma once
// 662200, used only under tp_row_prefix's disjoint, aligned LS guards
// and the same saved RZ/DAZ/FTZ scope. The low/high halves operate on
// even/odd cells so each load and store covers two consecutive cells.
#include <stdlib.h>
#include <stdio.h>
static __declspec(thread) int tp_row_wide_mode=-1;
static __declspec(thread) unsigned long long tp_row_wide_rows,tp_row_wide_cells;
static inline int tp_row_wide_enabled(void){
    if(__builtin_expect(tp_row_wide_mode<0,0)){
        const char *v=getenv("TP_ROW_WIDE"),*trace=getenv("TP_COMPARE_LISTS");
        tp_row_wide_mode=v && atoi(v)>0 ? (trace && atoi(trace)>0?2:1) : 0;
    }
    return tp_row_wide_mode;
}
static inline void tp_row_wide_record(unsigned bytes){
    tp_row_wide_cells+=bytes/16;
    unsigned long long n=++tp_row_wide_rows;
    if(n>=1024 && !(n&(n-1)))
        fprintf(stderr,"[tp-row-wide] bin=662200 optimized=%llu cells=%llu on this thread\n",
                tp_row_wide_cells,n*252);
}
static inline __m256i tp_row_bswap(__m256i v){
    const __m128i mask=_mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12);
    return _mm256_shuffle_epi8(v,_mm256_broadcastsi128_si256(mask));
}
static inline __m256 tp_row_column(const uint8_t *p,int lane){
    __m256 a=_mm256_loadu_ps((const float*)p);
    __m256 b=_mm256_loadu_ps((const float*)(p+32));
    __m256 c=_mm256_loadu_ps((const float*)(p+64));
    __m256 d=_mm256_loadu_ps((const float*)(p+96));
    __m256 ab=_mm256_shuffle_ps(a,b,0x88),cd=_mm256_shuffle_ps(c,d,0x88);
    __m256 v=lane?_mm256_shuffle_ps(ab,cd,0xdd):_mm256_shuffle_ps(ab,cd,0x88);
    return _mm256_castsi256_ps(tp_row_bswap(_mm256_castps_si256(v)));
}
static inline __m256 tp_row_neighbor(const uint8_t *x,const uint8_t *y,__m256 center,int delta){
    // All negative bit patterns compare below +0.5 on SPU, positive
    // magnitudes are ordered as unsigned bits even for extended singles.
    __m256i z=_mm256_castps_si256(tp_row_column(x+delta,2));
    __m256i low=_mm256_cmpgt_epi32(_mm256_set1_epi32(0x3f000000),z);
    return _mm256_blendv_ps(tp_row_column(y+delta,0),center,_mm256_castsi256_ps(low));
}
static inline __m256i tp_row_mag(__m256 x){
    return _mm256_and_si256(_mm256_castps_si256(x),_mm256_set1_epi32(0x7fffffff));
}
static inline __m256 tp_row_add(__m256 a,__m256 b){
    __m256 r;
    __asm__ volatile("vaddps %2,%1,%0":"=x"(r):"x"(a),"x"(b));
    return r;
}
static inline __m256 tp_row_mul(__m256 a,__m256 b){
    __m256 r;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(r):"x"(a),"x"(b));
    return r;
}
static inline void tp_row_write(uint8_t *p,__m256 v){
    _mm256_storeu_si256((__m256i*)p,tp_row_bswap(_mm256_castps_si256(v)));
}
static inline unsigned tp_row_wide(uint8_t *ls,unsigned a,unsigned b,unsigned dst){
    const __m256 k=_mm256_castsi256_ps(_mm256_set1_epi32(0xb8d1b716u));
    const __m256 lo=_mm256_castsi256_ps(_mm256_set1_epi32(0xbca3d70au));
    const __m256 hi=_mm256_castsi256_ps(_mm256_set1_epi32(0x3ca3d70au));
    unsigned i=0;
    for(;i<252u*16;i+=128){
        const uint8_t *x=ls+a+i,*y=ls+b+i;
        __m256 source=tp_row_column(x,0),z=tp_row_column(x,2),center=tp_row_column(y,0);
        __m256 l=tp_row_neighbor(x,y,center,-16),r=tp_row_neighbor(x,y,center,16);
        __m256 t=tp_row_neighbor(x,y,center,-0x1020),u=tp_row_neighbor(x,y,center,0x1020);
        // Six selected inputs <= 2^20 bound all intermediate values below
        // 2^43. Intermediate zero signs can only affect the final zero sign.
        __m256i m=_mm256_max_epi32(tp_row_mag(source),tp_row_mag(z));
        __m256i h=_mm256_max_epi32(tp_row_mag(l),tp_row_mag(r));
        __m256i v=_mm256_max_epi32(tp_row_mag(t),tp_row_mag(u));
        m=_mm256_max_epi32(m,_mm256_max_epi32(h,v));
        if(__builtin_expect(_mm256_movemask_ps(_mm256_castsi256_ps(
            _mm256_cmpgt_epi32(m,_mm256_set1_epi32(0x49800000))))!=0,0))break;
        __m256 sum=tp_row_add(u,tp_row_add(t,tp_row_add(l,r)));
        __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(sum):"x"(source),"x"(k));
        __m256 out=tp_row_mul(z,tp_row_mul(sum,_mm256_set1_ps(0.25f)));
        out=_mm256_min_ps(hi,_mm256_max_ps(lo,out));
        __m256i mag=tp_row_mag(out);
        __m256i zero=_mm256_cmpeq_epi32(mag,_mm256_setzero_si256());
        out=_mm256_castsi256_ps(_mm256_andnot_si256(zero,_mm256_castps_si256(out)));
        __m256 scaled=tp_row_mul(_mm256_castsi256_ps(mag),_mm256_set1_ps(64.f));
        __m256 a0=_mm256_unpacklo_ps(out,scaled),b0=_mm256_unpacklo_ps(z,_mm256_set1_ps(1.f));
        __m256 a1=_mm256_unpackhi_ps(out,scaled),b1=_mm256_unpackhi_ps(z,_mm256_set1_ps(1.f));
        tp_row_write(ls+dst+i,_mm256_shuffle_ps(a0,b0,0x44));
        tp_row_write(ls+dst+i+32,_mm256_shuffle_ps(a0,b0,0xee));
        // The final unrolled group reads to the end of the already
        // validated input window. Leave the last four writes to the lift.
        if(i==248u*16){i+=64;break;}
        tp_row_write(ls+dst+i+64,_mm256_shuffle_ps(a1,b1,0x44));
        tp_row_write(ls+dst+i+96,_mm256_shuffle_ps(a1,b1,0xee));
    }
    return i;
}
