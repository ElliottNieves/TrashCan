#pragma once
// 0x679a80, loop 0x838. Each cell writes two filtered components,
// its unchanged third component and a zero. Compute two cells together.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid_stencil_fast.h"
typedef struct {u128 xy,zz;} tp_stencil_pair;
static inline tp_stencil_pair tp_stencil_pack(u128 a,u128 b){
    tp_stencil_pair p;
    _mm_storeu_ps((float*)&p.xy,_mm_movelh_ps(tp_ps(a),tp_ps(b)));
    _mm_storeu_ps((float*)&p.zz,_mm_shuffle_ps(tp_ps(a),tp_ps(b),0xaa));
    return p;
}
static inline u128 tp_stencil_add(u128 sum,u128 a,u128 b){
    tp_stencil_pair p=tp_stencil_pack(a,b);
    return tp_fma(p.xy,p.zz,sum);
}
static inline int tp_stencil_mask(u128 m,int offset){
    u128 known=spu_cwd(spu_zero(),offset);
    return !memcmp(&m,&known,sizeof(m));
}
static __declspec(thread) int tp_stencil_mode=-1;
static __declspec(thread) unsigned long long tp_stencil_rows;
static inline int tp_grid_stencil(uint8_t *ls,unsigned src,unsigned count,unsigned dst,
                                  u128 lo,u128 hi,u128 put_z,u128 put_y,u128 put_x){
    if(tp_stencil_mode<0){
        const char *s=getenv("TP_COMPARE_LISTS"),*legacy=getenv("TP_LEGACY_GRID_STENCIL");
        tp_stencil_mode=legacy && atoi(legacy)?0:s && atoi(s)>0?2:1;
    }
    // Disjoint rows, no wrap, and exactly the original masks and limits.
    if(!tp_stencil_mode || count!=255 || ((src|dst)&15u) ||
       src<0x1020 || src>SPU_LS_SIZE-0x2020 || dst>SPU_LS_SIZE-0x1000 ||
       (dst<src+0x2020 && dst+0x1000>src-0x1020) ||
       spu__dw_get(lo,0)!=0xc1100000c1100000ull ||
       spu__dw_get(hi,0)!=0x4110000041100000ull ||
       (spu__dw_get(lo,1)|spu__dw_get(hi,1)) ||
       !tp_stencil_mask(put_z,8) || !tp_stencil_mask(put_y,4) || !tp_stencil_mask(put_x,0))return 0;
    if(tp_stencil_mode==2){
        unsigned long long n=++tp_stencil_rows;
        if(n>=1024 && !(n&(n-1)))
            fprintf(stderr,"[tp-grid-stencil] bin=679a80 rows=%llu on this thread\n",n);
    }
    if(dst<=TP_GRID_TAIL-254*16 && tp_empty_stencil(ls,src,0)){
        tp_clear_prefix(ls,dst,254);
        return 1;
    }
    u128 mul=spu_splat_u32(0x411425ecu),scale=spu_splat_u32(0x3d9a7546u);
    u128 low=spu_splat_u32(lo._u32[0]),high=spu_splat_u32(hi._u32[0]);
    unsigned old=tp_begin_rz();
    // Leave the final two cells to the generated loop for exact live-outs.
    if(tp_stencil_bounded(ls,src)){
#ifdef TP_SSE_GRID
        if(tp_stencil_unit(ls+src-0x1020))
            tp_stencil_fast(ls,src,dst,tp_ps(mul),tp_ps(scale),1);
        else
#endif
            tp_stencil_fast(ls,src,dst,tp_ps(mul),tp_ps(scale),0);
        _mm_setcsr(old);
        return 1;
    }
    for(unsigned off=0;off<254*16;off+=32){
        unsigned p=src+off;
        u128 a=tp_load(ls,p),b=tp_load(ls,p+16);
        tp_stencil_pair centers=tp_stencil_pack(a,b);
        u128 v=tp_fm(tp_fm(centers.xy,centers.zz),mul);
        v=tp_stencil_add(v,tp_load(ls,p-16),a);
        v=tp_stencil_add(v,b,tp_load(ls,p+32));
        v=tp_stencil_add(v,tp_load(ls,p-0x1020),tp_load(ls,p-0x1010));
        v=tp_stencil_add(v,tp_load(ls,p+0x1020),tp_load(ls,p+0x1030));
        v=tp_fm(v,scale);
        v=spu_selb(v,high,spu_fcgt(v,high));
        v=spu_selb(v,low,spu_fcgt(low,v));
        u128 first,second;
        _mm_storeu_ps((float*)&first,_mm_blend_ps(tp_ps(v),tp_ps(a),4));
        first._u32[3]=0;
        _mm_storeu_ps((float*)&second,_mm_movehl_ps(tp_ps(b),tp_ps(v)));
        second._u32[3]=0;
        tp_grid_mark(dst+off);
        tp_store(ls,dst+off,first);
        tp_grid_mark(dst+off+16);
        tp_store(ls,dst+off+16,second);
    }
    _mm_setcsr(old);
    return 1;
}
