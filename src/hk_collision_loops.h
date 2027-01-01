#pragma once
/* Included only in the reviewed collision image. Each loop is closed over
 * GPRs and local store. Never enter with LS diagnostics or watches active. */
#include "havok_math.h"

typedef struct { u128 yx, tmp, result; } tp_hkc_dot;

// Only the eight support temporaries move. The matrix uses the same
// registers on both layouts, including its own writes to r20..28.
#ifdef TP_HKC_EAST
enum { TP_HKC_TEMP = 19 };
#define TP_HKC_PC(matrix) ((matrix) ? "EB88" : "C480")
#else
enum { TP_HKC_TEMP = 18 };
#define TP_HKC_PC(matrix) ((matrix) ? "E868" : "C1B0")
#endif
static inline void tp_hkc_finish(u128 *g,u128 again,u128 select,tp_hkc_dot dot,u128 x,u128 y,u128 z){
    u128 *t=g+TP_HKC_TEMP;
    t[0]=again;t[1]=select;t[2]=dot.result;t[3]=z;
    t[4]=dot.tmp;t[5]=x;t[6]=dot.yx;t[7]=y;
}

/* Use one range check across each projection. No candidate store occurs
 * before the check. Re-evaluate extended lanes via the existing helpers. */
static inline __attribute__((always_inline)) tp_hkc_dot tp_hkc_project(
        u128 a,u128 b,u128 c,u128 d,u128 e,u128 f) {
    __m128i peak=_mm_setzero_si128();
    tp_hkc_dot dot;
    /* The three results are separately rounded in guest order under RZ.
     * A temporary -0 in a finite FMA addend can affect only the sign of
     * a zero. Canonicalize all three results and check all magnitudes. */
    __m128 r1,r2,r3;
#ifdef TP_SSE_GRID
    r1=tp_sse_mul(tp_ps(a),tp_ps(b));
    r2=tp_sse_madd(tp_ps(c),tp_ps(d),r1);
    r3=tp_sse_madd(tp_ps(e),tp_ps(f),r2);
#else
    __asm__ volatile("vmulps %2,%1,%0":"=x"(r1):"x"(tp_ps(a)),"x"(tp_ps(b)));
    r2=r1;
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(r2):"x"(tp_ps(c)),"x"(tp_ps(d)));
    r3=r2;
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(r3):"x"(tp_ps(e)),"x"(tp_ps(f)));
#endif
    dot.yx=tp_havok_value(r1,&peak);
    dot.tmp=tp_havok_value(r2,&peak);
    dot.result=tp_havok_value(r3,&peak);
    if(__builtin_expect(tp_havok_special(peak)!=0,0)){
        dot.yx=tp_fm(a,b);
        dot.tmp=tp_fma(c,d,dot.yx);
        dot.result=tp_fma(e,f,dot.tmp);
    }
    return dot;
}

static __declspec(noinline) void tp_hkc_ordered(u128 *g,uint8_t *ls) {
    u128 p=g[6],i=g[7],indices=g[8],best=g[9],index=g[80];
    const u128 limit=g[10],u=g[83],v=g[85],w=g[84],step=g[87];
    const uint32_t stack=g[1]._u32[0];
    u128 again,x,y,z,select;
    tp_hkc_dot dot;
    unsigned prev=tp_begin_rz();
    do {
        i=spu_ai(i,4);
        y=tp_load(ls,p._u32[0]+0x10);
        x=tp_load(ls,p._u32[0]);
        again=spu_cgt(limit,i);
        z=tp_load(ls,p._u32[0]+0x20);
        p=spu_ai(p,48);
        dot=tp_hkc_project(u,y,v,x,w,z);
        select=spu_fcgt(dot.result,best);
        indices=spu_selb(indices,index,select);
        index=tp_fa(index,step);
        best=spu_selb(best,dot.result,select);
        tp_store(ls,stack+0x30,indices);
        tp_store(ls,stack+0x20,best);
    } while(again._u32[0]);
    _mm_setcsr(prev);
    g[6]=p;g[7]=i;g[8]=indices;g[9]=best;
    tp_hkc_finish(g,again,select,dot,x,y,z);
    g[80]=index;
}

// C1B0/C480, after tp_hkc_eligible: 1..5 groups of four. Both
// outputs are stack scratch. Defer them until the complete support point
// has been selected, except when a later row can read an earlier store.
// This also lets every intermediate share one extended-range check.
static inline __attribute__((always_inline)) void tp_hkc_support(u128 *g,uint8_t *ls){
    const unsigned n=g[10]._u32[0],base=g[6]._u32[0],stack=g[1]._u32[0];
    const unsigned size=12*n,src=base&0x3fff0u;
    if(__builtin_expect((((stack+32u)-src)&0x3fff0u)<size ||
                        (((stack+48u)-src)&0x3fff0u)<size,0)){
        tp_hkc_ordered(g,ls);
        return;
    }
    u128 best=g[9],indices=g[8],index=g[80],select,x,y,z;
    const u128 u=g[83],v=g[85],w=g[84],step=g[87];
    // DAZ agrees with FCGT for exponent zero. Reject an extended initial
    // best even if a later projection would hide it. Indices and the
    // starting index are selected as raw words, including a signed zero.
    __m128i peak=_mm_and_si128(_mm_castps_si128(tp_ps(best)),_mm_set1_epi32(0x7fffffff));
    tp_hkc_dot dot;
    const unsigned prev=tp_begin_rz();
    #pragma clang loop unroll(full)
    for(unsigned j=0;j<5;j++){
        x=tp_load(ls,base+j*48);
        y=tp_load(ls,base+j*48+16);
        z=tp_load(ls,base+j*48+32);
        dot.yx=tp_havok_fm(&peak,u,y);
        dot.tmp=tp_havok_fma(&peak,v,x,dot.yx);
        dot.result=tp_havok_fma(&peak,w,z,dot.tmp);
        __m128 mask;
#ifdef TP_SSE_GRID
        mask=tp_ps(best);
        __asm__ volatile("cmpltps %1,%0":"+x"(mask):"x"(tp_ps(dot.result)));
#else
        __asm__ volatile("vcmpltps %2,%1,%0":"=x"(mask):"x"(tp_ps(best)),"x"(tp_ps(dot.result)));
#endif
        _mm_storeu_ps((float*)select._u32,mask);
        indices=spu_selb(indices,index,select);
        index=tp_havok_fa(&peak,index,step);
        best=spu_selb(best,dot.result,select);
        if(4*(j+1)==n)break;
    }
    _mm_setcsr(prev);
    if(__builtin_expect(tp_havok_special(peak)!=0,0)){
        tp_hkc_ordered(g,ls);
        return;
    }
    tp_store(ls,stack+0x30,indices);
    tp_store(ls,stack+0x20,best);
    g[6]=spu_ai(g[6],size);g[7]=spu_ai(g[7],n);g[8]=indices;g[9]=best;
    tp_hkc_finish(g,spu_cgt(g[10],g[7]),select,dot,x,y,z);
    g[80]=index;
}

static inline __attribute__((always_inline)) void tp_hkc_matrix(u128 *g,uint8_t *ls) {
    /* Each selector is 0x00010203, a splat of word zero. The original
     * loads and stores descend together, so row aliasing is observable. */
    u128 p=g[7],q=g[8],count=g[9],test;
    u128 row,x,y,z;
    tp_hkc_dot dot;
    unsigned prev=tp_begin_rz();
    #pragma clang loop unroll(full)
    for(int j=0;j<3;++j){
        count=spu_ai(count,-1);
        row=tp_load(ls,p._u32[0]);
        p=spu_ai(p,-16);
        test=spu_ceqi(count,-1);
        x=spu_splat_u32(row._u32[0]);
        y=spu_splat_u32(row._u32[1]);
        z=spu_splat_u32(row._u32[2]);
        dot=tp_hkc_project(x,g[6],y,g[12],z,g[13]);
        tp_store(ls,q._u32[0],dot.result);
        q=spu_ai(q,-16);
    }
    _mm_setcsr(prev);
    g[5]=test;g[7]=p;g[8]=q;g[9]=count;
    g[20]=dot.result;g[21]=z;g[22]=dot.tmp;g[23]=y;g[24]=dot.yx;
    g[25]=spu_rotqbyi(row,8);g[26]=spu_rotqbyi(row,4);g[27]=row;g[28]=x;
}

static __declspec(thread) int tp_hkc_mode=-1;
static __declspec(thread) unsigned long long tp_hkc_checks[2];
static __declspec(noinline) int tp_hkc_init(void){
    const char *env=getenv("TP_HK_COLLISION");
    return tp_hkc_mode=env && !strcmp(env,"1") ? 1 : env && !strcmp(env,"2") ? 2 : 0;
}
static inline int tp_hkc_eligible(spu_context *ctx,int matrix){
    if(g_spu_ls_rdiag || g_spu_ls_wdiag)return 0;
    const u128 *g=ctx->gpr;
    if(matrix){
        const uint32_t mask[4]={0x10203,0x10203,0x10203,0x10203};
        return g[9]._u32[0]==2 && !memcmp(g+11,mask,sizeof mask);
    }
    uint32_t n=g[10]._u32[0];
    return !g[7]._u32[0] && n && n<=20 && !(n&3);
}

/* Mode 2 uses a shadow local store. Copy every possible input before
 * performing any stores, including when inputs and outputs alias. The
 * original loop alone updates the live context and its local store. */
static __declspec(noinline) void tp_hkc_compare(spu_context *ctx,int matrix){
    u128 trial[128];
    uint8_t scratch[SPU_LS_SIZE];
    memcpy(trial,ctx->gpr,sizeof trial);
    unsigned start=trial[matrix?7:6]._u32[0];
    unsigned dest=matrix?trial[8]._u32[0]:trial[1]._u32[0]+0x30;
    unsigned reads=matrix?3:trial[10]._u32[0]*3/4;
    for(unsigned i=0;i<reads;++i){
        unsigned at=(start+(matrix?-16u:16u)*i)&0x3fff0u;
        memcpy(scratch+at,ctx->ls+at,16);
    }
    unsigned before=_mm_getcsr();
    if(matrix)tp_hkc_matrix(trial,scratch);
    else tp_hkc_support(trial,scratch);
    unsigned after=_mm_getcsr();
    _mm_setcsr(before);
    if(matrix)tp_hkc_ref_matrix(ctx);
    else tp_hkc_ref_support(ctx);
    int failed=after!=before || memcmp(trial,ctx->gpr,sizeof trial);
    for(unsigned i=0;i<(matrix?3u:2u);++i){
        unsigned at=(dest-16*i)&0x3fff0u;
        if(memcmp(scratch+at,ctx->ls+at,16))failed=1;
    }
    if(failed){
        fprintf(stderr,"[tp-hk-collision] mismatch pc=%s initial=%08x csr=%04x/%04x\n",
                TP_HKC_PC(matrix),start,before,after);
        tp_hkc_mode=0;
        return;
    }
    unsigned long long n=++tp_hkc_checks[matrix];
    if(!(n&(n-1)))
        fprintf(stderr,"[tp-hk-collision] pc=%s matched=%llu on this thread\n",
                TP_HKC_PC(matrix),n);
}

#define TP_HKC_RUN(which,matrix) \
static inline __attribute__((always_inline)) void tp_hkc_run_##which(spu_context *ctx){ \
    int mode=tp_hkc_mode; \
    if(__builtin_expect(mode<0,0))mode=tp_hkc_init(); \
    if(!mode || !tp_hkc_eligible(ctx,matrix))tp_hkc_ref_##which(ctx); \
    else if(mode==2)tp_hkc_compare(ctx,matrix); \
    else tp_hkc_##which(ctx->gpr,ctx->ls); \
}
TP_HKC_RUN(support,0)
TP_HKC_RUN(matrix,1)
#undef TP_HKC_RUN
