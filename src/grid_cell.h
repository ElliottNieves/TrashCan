#pragma once
// 0x67ec00 (0x66da80 in Japan/Asia), LS 0x8A8 through the first branch. Keep the original
// per-cell control flow and execute the straight-line math in one RZ scope.
#include <stdio.h>
#include <stdlib.h>
static __declspec(thread) int tp_grid_cell_mode=-1;
static __declspec(thread) unsigned long long tp_grid_cell_count;
static inline int tp_grid_cell_enabled(const spu_context *ctx){
    if(!(tp_private_job || tp_edge_simd) || g_spu_ls_rdiag || g_spu_ls_wdiag)return 0;
    if(tp_grid_cell_mode<0){
        const char *legacy=getenv("TP_LEGACY_GRID_CELL"), *compare=getenv("TP_COMPARE_LISTS");
        tp_grid_cell_mode=legacy && atoi(legacy)?0:compare && atoi(compare)>0?2:1;
    }
    if(!tp_grid_cell_mode)return 0;
    // All four words matter here, including the nonpreferred words of
    // temporary GPRs. The original limits are (-9,-9,0,0) and (9,9,0,0).
    const u128 *g=ctx->gpr;
    if(spu__dw_get(g[85],0)!=0xc1100000c1100000ull ||
       spu__dw_get(g[86],0)!=0x4110000041100000ull ||
       (spu__dw_get(g[85],1)|spu__dw_get(g[86],1)))return 0;
    if(tp_grid_cell_mode==2){
        unsigned long long n=++tp_grid_cell_count;
        if(n>=1024 && !(n&(n-1)))
            fprintf(stderr,"[tp-grid-cell] cells=%llu on this thread\n",n);
    }
    return 1;
}
// Adding 10 to a clamped coordinate yields a finite number in [1,19].
// CFLTS 173 truncates with no scaling. CSFLT 155 is exact in this range.
static inline u128 tp_grid_cell_int(u128 v){
    u128 out;
    _mm_storeu_si128((__m128i*)&out,_mm_cvttps_epi32(tp_ps(v)));
    return out;
}
static inline u128 tp_grid_cell_float(u128 v){
    u128 out;
    _mm_storeu_ps((float*)&out,_mm_cvtepi32_ps(_mm_loadu_si128((const __m128i*)&v)));
    return out;
}
