#pragma once
// Only the two direct stores through 0xA88 or 0x878.
// A mixed boundary calls guest code, so leave that entire cell untouched.
// The next lifted 0x8A8 regenerates every temporary written by these paths
// except addresses r15/r82, counter r83 and four region-specific outputs
// of 0x878. The generator checks the whole block before selecting a layout.
// Preserve the last 0x878 inputs in case later writes overlap its source.
#include "grid_advect_fast.h"
#include "grid_blank.h"
#include <stdio.h>

static __declspec(thread) int tp_interior_mode=-1;
static __declspec(thread) unsigned long long tp_inside_count,tp_wall_count,tp_lifted_count;
static inline int tp_interior_enabled(const spu_context *ctx){
#if defined(__clang__) && defined(__x86_64__) && defined(SPU_DIRECT_TAILCALLS)
    if(__builtin_expect(tp_interior_mode<0,0)){
        const char *v=getenv("TP_GRID_INTERIOR"),*checks=getenv("TP_COMPARE_LISTS");
        tp_interior_mode=v && atoi(v)>0 ? (checks && atoi(checks)>0 ? 2 : 1) : 0;
    }
    // Used only after the original tp_grid_cell_enabled guards.
    if(!tp_interior_mode || !ctx->gpr[83]._u32[0] || ctx->gpr[83]._u32[0]>255 ||
       ((ctx->gpr[1]._u32[0]|ctx->gpr[15]._u32[0]|ctx->gpr[82]._u32[0])&15u) ||
       g_spu_direct<=0 || !ctx->steps || ctx->int_enable)return 0;
    return !(g_spu_stack_reset_hint[(0x878>>2)&1023] ||
             g_spu_stack_reset_hint[(0x890>>2)&1023] ||
             g_spu_stack_reset_hint[(0x8a0>>2)&1023] ||
             g_spu_stack_reset_hint[(0x8a8>>2)&1023] ||
             g_spu_stack_reset_hint[(0xa88>>2)&1023]);
#else
    (void)ctx;
    return 0;
#endif
}
static inline __m128 tp_interior_pair(u128 a,u128 b){
    return _mm_unpackhi_ps(tp_ps(a),tp_ps(b));
}
// Clamped bilinear sampling as in grid_advect_fast.h, without the final
// scalar gain. Bits 2 and 3 of the result are replaced from the center.
static inline int tp_interior_sample(const uint8_t *ls,unsigned addr,u128 center,u128 *out){
    __m128 vel=tp_ps(center);
    if(tp_adv_large(tp_adv_abs(vel))&3)return 0;
    __m128 u=tp_adv_mul(vel,tp_ps(spu_splat_u32(0xc01374bcu)));
    u=_mm_max_ps(_mm_set1_ps(-9.f),_mm_min_ps(_mm_set1_ps(9.f),u));
    __m128 p;
#ifdef TP_SSE_GRID
    p=tp_sse_add(u,_mm_set1_ps(10.f));
#else
    __asm__ volatile("vaddps %2,%1,%0":"=x"(p):"x"(u),"x"(_mm_set1_ps(10.f)));
#endif
    __m128i ij=_mm_cvttps_epi32(p);
    __m128 frac=tp_adv_sub(p,_mm_cvtepi32_ps(ij));
    __m128 x=_mm_shuffle_ps(frac,frac,0),y=_mm_shuffle_ps(frac,frac,0x55);
    unsigned dx=(unsigned)_mm_cvtsi128_si32(ij)-10u;
    unsigned dy=(unsigned)_mm_extract_epi32(ij,1)-10u;
    unsigned pos=addr+16u*(dx+276u*dy);
    __m128 a=tp_ps(tp_load(ls,pos)), b=tp_ps(tp_load(ls,pos+16));
    __m128 c=tp_ps(tp_load(ls,pos+0x1140)), d=tp_ps(tp_load(ls,pos+0x1150));
    __m128i ab=_mm_max_epi32(tp_adv_abs(a),tp_adv_abs(b));
    __m128i cd=_mm_max_epi32(tp_adv_abs(c),tp_adv_abs(d));
    if(tp_adv_large(_mm_max_epi32(ab,cd))&3)return 0;
    __m128 top=tp_adv_lerp(a,b,x),bot=tp_adv_lerp(c,d,x);
    __m128 r=tp_adv_lerp(top,bot,y);
    r=_mm_max_ps(_mm_set1_ps(-9.f),_mm_min_ps(_mm_set1_ps(9.f),r));
    __m128i mask=_mm_cmpeq_epi32(tp_adv_abs(r),_mm_setzero_si128());
    _mm_storeu_si128((__m128i*)out,_mm_andnot_si128(mask,_mm_castps_si128(r)));
    return 1;
}
// Only inspect the whole row if future mask inputs cannot be overwritten
// by earlier cells. Bilinear samples themselves are still read in order.
static inline int tp_wall_span(unsigned addr,unsigned dst,unsigned cells){
    enum { count=255, size=count*16, pitch=0x1140 };
    return cells==count && addr>=2*pitch && addr<=SPU_LS_SIZE-2*pitch-size &&
           dst<=TP_GRID_TAIL-size && (dst+size<=addr-2*pitch || dst>=addr+2*pitch+size);
}
static inline int tp_empty_wall_row(const uint8_t *ls,unsigned addr,unsigned dst,unsigned cells){
    enum { count=255, pitch=0x1140 };
    if(!tp_wall_span(addr,dst,cells))return 0;
    const uint8_t *p=ls+addr;
    __m128i first=_mm_loadu_si128((const __m128i*)p);
    return _mm_testz_si128(first,first) &&
        tp_row_clear_bits(p-32,count+4) &&
        tp_row_clear_bits(p-pitch,count) && tp_row_clear_bits(p+pitch,count) &&
        tp_row_clear_bits(p-2*pitch,count) && tp_row_clear_bits(p+2*pitch,count);
}
static inline int tp_open_row(const uint8_t *ls,unsigned addr,unsigned dst,unsigned cells){
    if(!tp_wall_span(addr,dst,cells))return 0;
    const uint8_t *p=ls+addr;
    uint32_t center;
    memcpy(&center,p+8,sizeof center);
    if(center!=0x803f)return 0;
    for(int j=-2;j<=2;j++){
        const uint8_t *row=p+j*0x1140;
        if(!tp_grid_unit_weights(j?row:row-32,j?255:259))return 0;
    }
    return 1;
}
static inline void tp_grid_interior(spu_context *ctx,int eastern){
    if(!tp_interior_enabled(ctx))return;
    u128 *g=ctx->gpr;
    uint8_t *ls=ctx->ls;
    unsigned addr=g[15]._u32[0],dst=g[82]._u32[0];
    unsigned cells=g[83]._u32[0],i=0,walls=0;
    u128 n,s,nn,ss,z;
    unsigned old=tp_begin_rz();
    if(tp_empty_wall_row(ls,addr,dst,cells)){
        // Contiguous, non-wrapping stores below the descriptor. Recording
        // the highest address gives the same tracked range as every cell.
        tp_grid_mark(dst+(cells-1)*16);
        memset(ls+dst,0,cells*16);
        n=s=nn=ss=z=spu_zero();
        i=walls=cells;
    }else if(tp_open_row(ls,addr,dst,cells)){
        // The two products of four unit weights are exactly 1. Neither
        // branch can reach a wall. A rejected sample still stops the row.
        for(;i<cells;++i,addr+=16){
            u128 center=tp_load(ls,addr),out;
            if(!tp_interior_sample(ls,addr,center,&out))break;
            out._u32[2]=center._u32[2];out._u32[3]=0;
            tp_store(ls,dst+i*16,out);
        }
        if(i)tp_grid_mark(dst+(i-1)*16);
    }else for(;i<cells;++i,addr+=16,dst+=16){
        u128 up=tp_load(ls,addr-0x1140),down=tp_load(ls,addr+0x1140);
        u128 far_up=tp_load(ls,addr-0x2280),far_down=tp_load(ls,addr+0x2280);
        __m128 l=tp_interior_pair(tp_load(ls,addr-16),up);
        __m128 r=tp_interior_pair(tp_load(ls,addr+16),down);
        __m128 ll=tp_interior_pair(tp_load(ls,addr-32),far_up);
        __m128 rr=tp_interior_pair(tp_load(ls,addr+32),far_down);
        __m128i lr=_mm_max_epi32(tp_adv_abs(l),tp_adv_abs(r));
        __m128i far_lr=_mm_max_epi32(tp_adv_abs(ll),tp_adv_abs(rr));
        if(tp_adv_large(_mm_max_epi32(lr,far_lr))&3)break;
        __m128 m=tp_adv_mul(tp_adv_mul(l,r),tp_adv_mul(ll,rr));
        int low=_mm_movemask_ps(_mm_cmplt_ps(m,_mm_set1_ps(0.5f)))&3;
        u128 center=tp_load(ls,addr),out;
        if(!low){
            if(!tp_interior_sample(ls,addr,center,&out))break;
        }else if(low==3){
            out=spu_zero();
            n=up;s=down;nn=far_up;ss=far_down;
            ++walls;
        }else break;
        out._u32[2]=center._u32[2];out._u32[3]=0;
        if(low)z=out;
        tp_grid_mark(dst);
        tp_store(ls,dst,out);
    }
    if(walls){
        u128 v=tp_fm(tp_fm(n,s),tp_fm(nn,ss));
        g[eastern?78:77]=spu_fcgt(spu_ilhu(0x3f00),spu_rotqbyi(v,8));
        g[eastern?79:78]=z;
        g[eastern?80:79]=spu_zero();
        g[eastern?6:80]=spu_cwd(g[1],8);
    }
    _mm_setcsr(old);
    g[15]=spu_ai(g[15],(int)i*16);
    g[82]=spu_ai(g[82],(int)i*16);
    g[83]=spu_ai(g[83],-(int)i);
    if(tp_interior_mode==2){
        tp_inside_count+=i-walls;tp_wall_count+=walls;
        unsigned long long calls=++tp_lifted_count;
        if(calls>=1024 && !(calls&(calls-1)))
            fprintf(stderr,"[tp-interior] inside=%llu wall=%llu calls=%llu on this thread\n",
                    tp_inside_count,tp_wall_count,calls);
    }
}
