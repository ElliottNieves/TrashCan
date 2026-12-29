#pragma once
/* 0xC1B0, US hkpCollide. The three coordinate vectors and projection
 * are processed exactly in guest order. Preserve both stores even in
 * the unusual case where a later input aliases the stack scratch area.
 * Caller must decline if local-store diagnostic callbacks are active. */
#include "grid_math.h"
static __declspec(noinline) void tp_havok_scan(u128 *g,uint8_t *ls) {
    u128 p=g[6],i=g[7],indices=g[8],best=g[9],index=g[80];
    u128 x,y,z,product,tmp,projection,select,again;
    const u128 limit=g[10],u=g[83],v=g[85],w=g[84],step=g[87];
    const unsigned stack=g[1]._u32[0];
    const unsigned previous=tp_begin_rz();
    do {
        i=spu_ai(i,4);
        y=tp_load(ls,p._u32[0]+0x10);
        x=tp_load(ls,p._u32[0]);
        again=spu_cgt(limit,i);
        z=tp_load(ls,p._u32[0]+0x20);
        p=spu_ai(p,48);
        product=tp_fm(u,y);
        tmp=tp_fma(v,x,product);
        projection=tp_fma(w,z,tmp);
        select=spu_fcgt(projection,best);
        indices=spu_selb(indices,index,select);
        index=tp_fa(index,step);
        best=spu_selb(best,projection,select);
        tp_store(ls,stack+0x30,indices);
        tp_store(ls,stack+0x20,best);
    } while(again._u32[0]!=0);
    _mm_setcsr(previous);
    g[6]=p;g[7]=i;g[8]=indices;g[9]=best;
    g[18]=again;g[19]=select;g[20]=projection;g[21]=z;
    g[22]=tmp;g[23]=x;g[24]=product;g[25]=y;g[80]=index;
}
