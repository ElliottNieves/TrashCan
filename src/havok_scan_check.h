#pragma once
/* Included after the byte-checked lifted loop (tp_scan_reference). The
 * diagnostic uses private shadow rows. The only real LS writes in mode
 * 2 are performed by the unmodified generated loop. */
#include "havok_scan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static __declspec(thread) int tp_scan_mode=-1;
static __declspec(thread) unsigned long long tp_scan_matches;

static __declspec(noinline) void tp_scan_compare(spu_context *ctx) {
    u128 trial[128];
    uint8_t scratch[SPU_LS_SIZE];
    memcpy(trial,ctx->gpr,sizeof trial);
    const uint32_t p=trial[6]._u32[0],rows=trial[10]._u32[0]/4;
    const uint32_t a=(trial[1]._u32[0]+0x20)&0x3fff0u;
    const uint32_t b=(trial[1]._u32[0]+0x30)&0x3fff0u;
    /* Only these <=15 qwords can be read. All register inputs were
     * copied. Copy initial rows once in case they alias the outputs. */
    for(unsigned i=0;i<rows*3;i++) {
        unsigned offset=(p+16*i)&0x3fff0u;
        memcpy(scratch+offset,ctx->ls+offset,16);
    }
    unsigned before=_mm_getcsr();
    tp_havok_scan(trial,scratch);
    unsigned after=_mm_getcsr();
    if(before!=after)_mm_setcsr(before);
    tp_scan_reference(ctx);
    if(before!=after || memcmp(trial,ctx->gpr,sizeof trial) ||
       memcmp(scratch+a,ctx->ls+a,16) || memcmp(scratch+b,ctx->ls+b,16)) {
        fprintf(stderr,"[tp-havok-scan] mismatch initial=%08x rows=%u\n",p,rows);
        tp_scan_mode=0;
        return;
    }
    unsigned long long n=++tp_scan_matches;
    if(!(n & (n-1)))
        fprintf(stderr,"[tp-havok-scan] matched=%llu calls on this thread\n",n);
}

static __inline void tp_scan_run(spu_context *ctx) {
    int mode=tp_scan_mode;
    if(__builtin_expect(mode<0,0)) {
        const char *v=getenv("TP_HAVOK_SCAN");
        tp_scan_mode=mode=v && !strcmp(v,"1") ? 1 : v && !strcmp(v,"2") ? 2 : 0;
        if(mode && getenv("TP_GRID_BENCH"))
            fprintf(stderr,"[tp-havok-scan] mode=%d on this thread\n",mode);
    }
    uint32_t n=ctx->gpr[10]._u32[0];
    if(!mode || g_spu_ls_rdiag || g_spu_ls_wdiag || ctx->gpr[7]._u32[0] ||
       !n || n>20 || (n&3))tp_scan_reference(ctx);
    else if(mode==2)tp_scan_compare(ctx);
    else tp_havok_scan(ctx->gpr,ctx->ls);
}
