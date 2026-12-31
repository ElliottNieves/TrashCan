#pragma once
// Called only within the stencil's disjoint, non-wrapping row and
// round-toward-zero scope. Guard all three rows before the first write.
// |input| <= 2^20 keeps each product <= 2^40 and every sum < 2^44.
// No extended exponent is possible. A signed zero cannot affect a
// nonzero term in this sequence. Normalize zeros before storing X/Y.
// Z is the original unmodified word. The fourth word is always +0.
static inline int tp_stencil_bounded(const uint8_t *ls,unsigned src){
    // In big-endian storage the first byte holds the sign and the
    // high seven exponent bits. Reject 0x49 and above conservatively.
    const uint8_t *first=ls+src-0x1020;
#ifdef TP_SSE_GRID
    __m128i maximum=_mm_setzero_si128();
    for(unsigned i=0;i<0x3020;i+=16){
        __m128i raw=_mm_loadu_si128((const __m128i_u *)(first+i));
        maximum=_mm_max_epu8(maximum,_mm_and_si128(raw,_mm_set1_epi32(0x7f)));
    }
    const __m128i bad=_mm_cmpgt_epi8(maximum,_mm_set1_epi8(0x48));
    return _mm_testz_si128(bad,bad);
#else
    __m256i maximum=_mm256_setzero_si256();
    for(unsigned i=0;i<0x3020;i+=32){
        __m256i raw=_mm256_loadu_si256((const __m256i_u *)(first+i));
        maximum=_mm256_max_epu8(maximum,_mm256_and_si256(raw,_mm256_set1_epi32(0x7f)));
    }
    const __m256i bad=_mm256_cmpgt_epi8(maximum,_mm256_set1_epi8(0x48));
    return _mm256_testz_si256(bad,bad);
#endif
}

static inline __m128 tp_stencil_mul(__m128 x,__m128 weight){
#ifdef TP_SSE_GRID
    return tp_sse_mul(x,weight);
#else
    __m128 result;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(result):"x"(x),"x"(weight));
    return result;
#endif
}

static inline __m128 tp_stencil_accum(__m128 sum,__m128 a,__m128 b){
    __m128 xy=_mm_movelh_ps(a,b);
    __m128 weight=_mm_shuffle_ps(a,b,0xaa);
#ifdef TP_SSE_GRID
    return tp_sse_madd(xy,weight,sum);
#else
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(sum):"x"(xy),"x"(weight));
    return sum;
#endif
}

static inline __m128 tp_stencil_read(const uint8_t *p){
    return _mm_castsi128_ps(tp_swap(_mm_loadu_si128((const __m128i_u *)p)));
}

static inline void tp_stencil_write(uint8_t *p,__m128 value){
    __m128i bits=tp_swap(_mm_castps_si128(value));
    _mm_storeu_si128((__m128i_u *)p,_mm_blend_epi16(bits,_mm_setzero_si128(),0xc0));
}

#ifndef TP_SSE_GRID
// Each 128-bit half processes two cells of the same parity.
static inline __m256 tp_stencil_pair_load(const uint8_t *p){
    const __m256i reverse=_mm256_setr_epi8(
        3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12,
        3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12);
    return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i_u *)p),reverse));
}
static inline __m256 tp_stencil_mul4(__m256 xy,__m256 w){
    __m256 result;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(result):"x"(xy),"x"(w));
    return result;
}
static inline __m256 tp_stencil_add4(__m256 sum,__m256 a,__m256 b){
    const __m256 xy=_mm256_shuffle_ps(a,b,0x44),zz=_mm256_shuffle_ps(a,b,0xaa);
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(sum):"x"(xy),"x"(zz));
    return sum;
}
static inline void tp_stencil_save4(uint8_t *ls,unsigned address,__m256 v){
    const __m256i reverse=_mm256_setr_epi8(
        3,2,1,0,7,6,5,4,11,10,9,8,-1,-1,-1,-1,
        3,2,1,0,7,6,5,4,11,10,9,8,-1,-1,-1,-1);
    tp_grid_mark(address);
    tp_grid_mark(address+16);
    _mm256_storeu_si256((__m256i_u *)(ls+address),_mm256_shuffle_epi8(_mm256_castps_si256(v),reverse));
}
static inline void tp_stencil_four(uint8_t *ls,unsigned src,unsigned dst,__m128 mul,__m128 scale){
    for(unsigned off=0;off<252*16;off+=64){
        const uint8_t *p=ls+src+off;
        __m256 a=tp_stencil_pair_load(p),b=tp_stencil_pair_load(p+32);
        __m256 v=tp_stencil_mul4(_mm256_shuffle_ps(a,b,0x44),_mm256_shuffle_ps(a,b,0xaa));
        v=tp_stencil_mul4(v,_mm256_broadcastss_ps(mul));
        __m256 mid=tp_stencil_pair_load(p+16);
        v=tp_stencil_add4(v,tp_stencil_pair_load(p-16),mid);
        v=tp_stencil_add4(v,mid,tp_stencil_pair_load(p+48));
        v=tp_stencil_add4(v,tp_stencil_pair_load(p-0x1020),tp_stencil_pair_load(p-0x1000));
        v=tp_stencil_add4(v,tp_stencil_pair_load(p+0x1020),tp_stencil_pair_load(p+0x1040));
        v=tp_stencil_mul4(v,_mm256_broadcastss_ps(scale));
        v=_mm256_max_ps(_mm256_set1_ps(-9.f),_mm256_min_ps(_mm256_set1_ps(9.f),v));
        v=_mm256_andnot_ps(_mm256_cmp_ps(v,_mm256_setzero_ps(),_CMP_EQ_OQ),v);
        tp_stencil_save4(ls,dst+off,_mm256_blend_ps(v,a,0x44));
        tp_stencil_save4(ls,dst+off+32,_mm256_blend_ps(_mm256_shuffle_ps(v,v,0xee),b,0x44));
    }
}
#endif

static inline void tp_stencil_fast(uint8_t *ls,unsigned src,unsigned dst,__m128 mul,__m128 scale){
    unsigned off=0;
#ifndef TP_SSE_GRID
    tp_stencil_four(ls,src,dst,mul,scale);
    off=252*16;
#endif
    for(;off<254*16;off+=32){
        const uint8_t *p=ls+src+off;
        __m128 a=tp_stencil_read(p),b=tp_stencil_read(p+16);
        __m128 v=tp_stencil_mul(_mm_movelh_ps(a,b),_mm_shuffle_ps(a,b,0xaa));
        v=tp_stencil_mul(v,mul);
        v=tp_stencil_accum(v,tp_stencil_read(p-16),a);
        v=tp_stencil_accum(v,b,tp_stencil_read(p+32));
        v=tp_stencil_accum(v,tp_stencil_read(p-0x1020),tp_stencil_read(p-0x1010));
        v=tp_stencil_accum(v,tp_stencil_read(p+0x1020),tp_stencil_read(p+0x1030));
        v=tp_stencil_mul(v,scale);
        v=_mm_max_ps(_mm_set1_ps(-9.f),_mm_min_ps(_mm_set1_ps(9.f),v));
        v=_mm_andnot_ps(_mm_cmpeq_ps(v,_mm_setzero_ps()),v);
        tp_grid_mark(dst+off);
        tp_stencil_write(ls+dst+off,_mm_blend_ps(v,a,4));
        tp_grid_mark(dst+off+16);
        tp_stencil_write(ls+dst+off+16,_mm_movehl_ps(b,v));
    }
}
