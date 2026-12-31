#pragma once
// Three US 01.00 grid jobs run the same 256-cell bilinear lookup at LS 0x838.
// Compute X and Y once per cell. Keep all four interpolated words, each
// arithmetic rounding point and every LS read/write in original cell order.
// The final lifted iteration regenerates all temporary registers and flags.
#include <stdio.h>
#include <stdlib.h>
#include "grid_advect_fast.h"
#ifdef TP_GRID_LOW
#include "grid_blank.h"
#endif
static inline u128 tp_grid_broadcast(u128 v,unsigned i){
    return spu_splat_u32(v._u32[i]);
}
static inline int tp_grid_advect(uint8_t *ls,unsigned base,unsigned count,unsigned dst,
                                 unsigned velocity,u128 lo,u128 hi,int variant){
    static __declspec(thread) int use=-1;
    static __declspec(thread) unsigned rows;
    if(use<0){
        const char *s=getenv("TP_COMPARE_LISTS");
        use=getenv("TP_LEGACY_ADVECTION")?0:s && atoi(s)>0?2:1;
    }
    if(!use || count!=255 || lo._u32[0]!=0xc1100000u || lo._u32[1]!=0xc1100000u ||
        hi._u32[0]!=0x41100000u || hi._u32[1]!=0x41100000u)return 0;
    if(use==2 && ++rows==1024)
        fprintf(stderr,"[tp-grid-row] variant=%d rows=%u\n",variant,rows);
    const u128 mul=spu_splat_u32(0xc01374bcu);
    const u128 factor=spu_splat_u32(variant==0?0x3f6b851eu:variant==1?0x3f7eb851u:0x3f7ae147u);
    int fast=tp_advect_fast_enabled();
    unsigned old=tp_begin_rz();
    unsigned start=0;
#ifdef TP_GRID_LOW
    // Private scratch has no observers during this loop. The entire range
    // must be below the descriptor so its last store marks the high water
    // exactly as the 255 separate stores would. Keep the lifted final cell.
    // Variant 2 derives its gain from the product of all four taps.
    // The same all-bits-zero proof covers that product and the sample.
    if(fast && tp_private_job && dst<=TP_GRID_TAIL-255*16 &&
       tp_blank_row(ls,base,dst,velocity)){
        tp_grid_mark(dst+254*16);
        start=255*16;
    }else
#endif
    if(fast)start=tp_advect_prefix(ls,base,dst,velocity,tp_ps(mul),tp_ps(factor),variant);
    for(unsigned off=start;off<255*16;off+=16){
        u128 vel=tp_load(ls,velocity+off);
        u128 u=tp_fm(vel,mul);
        u=spu_selb(u,hi,spu_fcgt(u,hi));
        u=spu_selb(u,lo,spu_fcgt(lo,u));
        u128 p=tp_fa(u,spu_ilhu(0x4120));
        // Preferred words are clamped to [1,19] before CFLTS 173.
        // Conversion back to single (CSFLT 155) is exact in this range.
        __m128i ij=_mm_cvttps_epi32(tp_ps(p));
        u128 integral;
        _mm_storeu_ps((float*)&integral,_mm_cvtepi32_ps(ij));
        u128 frac=tp_fs(p,integral);
        u128 x=tp_grid_broadcast(frac,0), y=tp_grid_broadcast(frac,1);
        unsigned dx=(unsigned)_mm_cvtsi128_si32(ij)-10u;
        unsigned dy=(unsigned)_mm_extract_epi32(ij,1)-10u;
        unsigned pos=base+off+16u*(dx+276u*dy);
        u128 a=tp_load(ls,pos), b=tp_load(ls,pos+16);
        u128 c=tp_load(ls,pos+0x1140), d=tp_load(ls,pos+0x1150);
        u128 top=tp_fma(tp_fs(b,a),x,a);
        u128 bot=tp_fma(tp_fs(d,c),x,c);
        u128 value=tp_fma(tp_fs(bot,top),y,top);
        u128 gain=factor;
        if(variant==1)gain=tp_grid_broadcast(tp_fm(vel,factor),2);
        if(variant==2){
            u128 weights=tp_fm(tp_fm(tp_fm(a,b),c),d);
            gain=tp_grid_broadcast(tp_fm(weights,factor),2);
        }
#ifdef TP_GRID_LOW
        tp_grid_mark(dst+off);
#endif
        tp_store(ls,dst+off,tp_fm(value,gain));
    }
    _mm_setcsr(old);
    if(use==2 && fast){
        static __declspec(thread) unsigned long long sampled,optimized;
        optimized+=start/16;
        if(++sampled==1024 || (sampled>=16384 && !(sampled&(sampled-1))))
            fprintf(stderr,"[tp-advect-fast] variant=%d optimized=%llu cells=%llu on this thread\n",
                    variant,optimized,sampled*255);
    }
    return 1;
}
