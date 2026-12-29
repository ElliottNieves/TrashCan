#pragma once
/* 0x1A510 arithmetic segment from the verified hkpCollide job. Two
 * independent directions occupy low and high AVX2 halves. The two adds
 * in each half keep the source's rotate-by-8 then rotate-by-4 order. */
static inline __attribute__((always_inline)) __m256i tp_hka_value(__m256 result,__m256i *peak){
    __m256i bits=_mm256_castps_si256(result);
    __m256i mag=_mm256_and_si256(bits,_mm256_set1_epi32(0x7fffffff));
    *peak=_mm256_max_epi32(*peak,mag);
    return _mm256_andnot_si256(_mm256_cmpeq_epi32(mag,_mm256_setzero_si256()),bits);
}
static inline __attribute__((always_inline)) void tp_hka_store(u128 *g,__m256i x,int lo,int hi){
    _mm_storeu_si128((__m128i_u*)(g+lo),_mm256_castsi256_si128(x));
    _mm_storeu_si128((__m128i_u*)(g+hi),_mm256_extracti128_si256(x,1));
}
static inline __attribute__((always_inline)) void tp_hka_pair(
        __m256i *peak,u128 *g,int a,int b,int c,int d,
        int x,int y,int xr,int yr,int xs,int ys,int x1,int y1,
        int x2,int y2,int xm,int ym,int xf,int yf){
    __m256 u=_mm256_set_m128(tp_ps(g[c]),tp_ps(g[a]));
    __m256 v=_mm256_set_m128(tp_ps(g[d]),tp_ps(g[b]));
    __m256 r;
    __asm__ volatile("vmulps %2,%1,%0":"=x"(r):"x"(u),"x"(v));
    __m256i p=tp_hka_value(r,peak);
    __m256i rotate8=_mm256_shuffle_epi32(p,_MM_SHUFFLE(1,0,3,2));
    __m256i rotate4=_mm256_shuffle_epi32(p,_MM_SHUFFLE(0,3,2,1));
    __asm__ volatile("vaddps %2,%1,%0":"=x"(r):"x"(p),"x"(rotate8));
    __m256i first=tp_hka_value(r,peak);
    __asm__ volatile("vaddps %2,%1,%0":"=x"(r):"x"(first),"x"(rotate4));
    __m256i sum=tp_hka_value(r,peak);
    __m256i masked=_mm256_and_si256(sum,_mm256_broadcastsi128_si256(
                                      _mm_loadu_si128((const __m128i_u*)(g+96))));
    __asm__ volatile("vmulps %2,%1,%0":"=x"(r):"x"(sum),"x"(masked));
    __m256i scaled=tp_hka_value(r,peak);
    tp_hka_store(g,p,x,y);
    tp_hka_store(g,rotate8,xr,yr);
    tp_hka_store(g,rotate4,xs,ys);
    tp_hka_store(g,first,x1,y1);
    tp_hka_store(g,sum,x2,y2);
    tp_hka_store(g,masked,xm,ym);
    tp_hka_store(g,scaled,xf,yf);
}

static __declspec(noinline) void tp_hka_fast(u128 *g){
    __m128i peak=_mm_setzero_si128();
    __m256i wide=_mm256_setzero_si256();
    const u128 old32=g[32];
    unsigned prev=tp_begin_rz();
    tp_hka_pair(&wide,g,10,82,15,82, 77,75,7,79,70,67,69,66,59,56,60,58,43,47);
    tp_hka_pair(&wide,g,12,83,9,83,  73,65,76,72,64,50,63,49,53,37,54,38,36,26);
    tp_hka_pair(&wide,g,8,82,14,83,  68,71,78,74,57,62,55,61,46,51,48,52,32,35);
    u128 p=tp_havok_fma(&peak,g[6],g[33],old32);
    u128 q=tp_havok_fma(&peak,g[4],g[25],p);
    peak=_mm_max_epi32(peak,_mm_max_epi32(_mm256_castsi256_si128(wide),
                                         _mm256_extracti128_si256(wide,1)));
    _mm_setcsr(prev);
    if(__builtin_expect(tp_havok_special(peak)!=0,0)){
        /* GPR 32 is the only pair destination live on entry. The source
         * also reads 3, 10 and 33, which remain untouched until success.
         * The reference overwrites every partial result on this path. */
        g[32]=old32;
        tp_hka_ref(g);
        _mm_setcsr(prev);
        return;
    }
    g[18]=p;g[20]=q;
    g[24]=tp_shuffle(g[19],g[19],g[84]);
    g[33]=spu_ceq(g[11],g[3]);
    g[10]=spu_il(1);
    g[3]=spu_ai(g[86],1);
    g[45]=spu_fcgt(g[81],g[47]);
}

static __declspec(thread) unsigned long long tp_hka_checks;
static __declspec(noinline) void tp_hka_compare(u128 *g){
    u128 trial[128];
    memcpy(trial,g,sizeof trial);
    unsigned prev=_mm_getcsr();
    tp_hka_fast(trial);
    unsigned after=_mm_getcsr();
    _mm_setcsr(prev);
    tp_hka_ref(g);
    if(prev!=after || memcmp(g,trial,sizeof trial)){
        fprintf(stderr,"[tp-hk-collision] mismatch pc=1A510 csr=%04x/%04x\n",prev,after);
        tp_hkc_mode=0;
        return;
    }
    unsigned long long n=++tp_hka_checks;
    if(!(n&(n-1)))fprintf(stderr,"[tp-hk-collision] pc=1A510 matched=%llu on this thread\n",n);
}
static inline void tp_hka_run(u128 *g){
    int mode=tp_hkc_mode;
    if(__builtin_expect(mode<0,0))mode=tp_hkc_init();
    if(!mode || (_mm_getcsr()&0xffc0u)!=0x1f80u)tp_hka_ref(g);
    else if(mode==2)tp_hka_compare(g);
    else tp_hka_fast(g);
}
