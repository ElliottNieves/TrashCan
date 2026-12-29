#pragma once
// US job 67ec00, 0x1B50. A pair of 64-bit SPU words contains the
// normalized dividend and divisor. Only the preferred pair controls FSM.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static __declspec(thread) int tp_grid_div_mode=-1;
static __declspec(thread) unsigned long long tp_grid_div_hits;
static inline int tp_grid_div_prefix(spu_context *ctx){
#if defined(__clang__) && defined(__x86_64__) && defined(SPU_DIRECT_TAILCALLS)
    if(!(tp_private_job || tp_edge_simd) || g_spu_ls_rdiag || g_spu_ls_wdiag ||
       g_spu_direct<=0 || !ctx->steps || ctx->int_enable ||
       g_spu_stack_reset_hint[(0x1b64>>2)&1023] ||
       g_spu_stack_reset_hint[(0x1b78>>2)&1023])return 0;
    if(tp_grid_div_mode<0){
        const char *compare=getenv("TP_COMPARE_LISTS"), *legacy=getenv("TP_LEGACY_GRID_DIV");
        tp_grid_div_mode=legacy && atoi(legacy)?0:compare && atoi(compare)>0?2:1;
    }
    if(!tp_grid_div_mode)return 0;
    // BG + SHUFB + SFX propagates the low-word borrow to the high word.
    static const unsigned char borrow[16]={4,5,6,7,192,192,192,192,12,13,14,15,192,192,192,192};
    u128 *g=ctx->gpr;
    uint64_t d=spu__dw_get(g[8],0), n=spu__dw_get(g[9],0);
    if(!d || d>UINT64_MAX/2 || n>=2*d || g[5]._u32[0]!=(d>n?UINT32_MAX:0u) ||
       memcmp(ctx->ls+0x22a0,borrow,16))return 0;
    // 60 compare/subtract/double steps. The guards prevent a guest shift
    // wrapping and ensure the high dividend limb is strictly less than d.
    uint64_t q,r;
    __asm__ volatile("divq %4" : "=a"(q),"=d"(r) : "a"(n<<59),"d"(n>>5),"r"(d) : "cc");
    spu__dw_put(&g[9],0,r<<1);
    spu__dw_put(&g[9],1,0);
    g[10]=spu_il(60);
    for(int i=0;i<2;i++){
        spu__dw_put(&g[11],i,1);
        spu__dw_put(&g[12],i,q<<1);
    }
    // The final comparison, final step and all rounding run as lifted.
    if(tp_grid_div_mode==2){
        unsigned long long count=++tp_grid_div_hits;
        if(!(count&(count-1)))
            fprintf(stderr,"[tp-grid-div] bin=67ec00 prefixes=%llu on this thread\n",count);
    }
    return 1;
#else
    (void)ctx;
    return 0;
#endif
}
