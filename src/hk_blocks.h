#pragma once
#ifndef HK_EASTERN_TASK
#include "havok_math.h"
#endif
#include "hk_retry.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Generated Havok tasks only. Limit the non-default MXCSR to basic
// blocks that have no exits or externally observable calls. Validation
// computes each reference before the destination register changes.
static __declspec(thread) int hk_ops_mode=-1, hk_args_mode=-1;
static __declspec(thread) unsigned long long hk_args_checked;
static __declspec(noinline) void hk_init_modes(void){
    const char *o=getenv("TP_HK_BLOCKS"), *p=getenv("TP_HK_PARAMS");
    hk_ops_mode=o && !strcmp(o,"2")?2:o && !strcmp(o,"1");
    hk_args_mode=p && !strcmp(p,"2")?2:p && !strcmp(p,"1");
    if(getenv("SPU_CHHIST"))hk_args_mode=0;
}
static inline int hk_try_ops(void){
    if(__builtin_expect(hk_ops_mode<0,0))hk_init_modes();
    return hk_ops_mode && !g_spu_ls_rdiag && !g_spu_ls_wdiag;
}
static inline int hk_try_args(void){
    if(__builtin_expect(hk_args_mode<0,0))hk_init_modes();
    return hk_args_mode;
}
static __declspec(noinline) void hk_report(unsigned long long *total,const char* what,int failed,int line){
    unsigned long long count=++*total;
    if(failed || !(count&(count-1)))
        fprintf(stderr,"[tp-hk-basic] %s %s=%llu image=%s line=%d\n",
          failed?"mismatch":"verified",what,count,HK_UNIT_NAME,line);
    if(failed)abort();
}
#ifndef HK_EASTERN_TASK
static __declspec(thread) unsigned long long hk_ops_checked;
static __declspec(noinline) u128 hk_compare(u128 out,u128 a,u128 b,u128 c,int op,int line){
    u128 ref=op==0?spu_fa_ref(a,b):op==1?spu_fs_ref(a,b):op==2?spu_fm_ref(a,b):
        op==3?spu_fma_ref(a,b,c):op==4?spu_fms_ref(a,b,c):spu_fnms_ref(a,b,c);
    hk_report(&hk_ops_checked,"vectors",memcmp(&out,&ref,sizeof(out))!=0,line);
    return ref;
}
#define HK_DO(name,opcode,a,b,c,...) (__builtin_expect(hk_ops_mode==2,0) ? \
    hk_compare(tp_##name(__VA_ARGS__),a,b,c,opcode,__LINE__) : tp_##name(__VA_ARGS__))
#define hk_fa(a,b) HK_DO(fa,0,a,b,a,a,b)
#define hk_fs(a,b) HK_DO(fs,1,a,b,a,a,b)
#define hk_fm(a,b) HK_DO(fm,2,a,b,a,a,b)
#define hk_fma(a,b,c) HK_DO(fma,3,a,b,c,a,b,c)
#define hk_fms(a,b,c) HK_DO(fms,4,a,b,c,a,b,c)
#define hk_fnms(a,b,c) HK_DO(fnms,5,a,b,c,a,b,c)
#endif
