#pragma once
#include "oil_surface.h"
#include <stdlib.h>

/* Bit 0 requests the matched completed layer and the display-only pose.
 * Bit 1 records a diagnostic replay. A plain 2 observes original reads,
 * while 3 verifies both new endpoints. All modes are opt-in. */
static inline unsigned tp_oil_surface_flags(void){
    const char *v=getenv("TP_OIL_SURFACE");
    if(!v || v[0]<'1' || v[0]>'3' || v[1])return 0;
    unsigned mode=(unsigned)(v[0]-'0');
    if(mode&2){
        const char *bench=getenv("TP_GRID_BENCH"), *replay=getenv("TP_REPLAY_PAD");
        if(!bench || strcmp(bench,"1") || !replay || strcmp(replay,"1") ||
           getenv("TP_INTERACTIVE"))return 0;
    }
    const char *motion=getenv("TP_WATER_MOTION");
    if((mode&1) && motion && !strcmp(motion,"0"))return 0;
    return mode;
}

/* In 0x143770 the oil sheet's lower front edge takes WaterSurface Y.
 * Both edges take the oil row's alpha, and only the upper edge takes
 * the oil row's Y. Read all four meshes after this producer finishes.
 * No source data, event or simulation state is modified. */
static inline void tp_oil_publish(tp_water_snapshot *s,unsigned flip,const uint8_t *manager) {
    if(s->valid && s->flip==flip) {
        s->valid=2;
        return;
    }
    s->flip=flip;
    s->valid=1;
    s->original[0]=manager+TP_OIL_GRID_OFFSET;
    s->original[1]=manager+TP_OIL_FACE_OFFSET;
    memcpy(s->grid,s->original[0],sizeof(s->grid));
    memcpy(s->face,s->original[1],sizeof(s->face));
}
static inline int tp_oil_coherent(const tp_water_snapshot *water,const tp_water_snapshot *oil) {
    if(water->valid!=1 || oil->valid!=1 || oil->flip!=water->flip ||
       (uintptr_t)oil->original[0]-(uintptr_t)water->original[0]!=TP_OIL_GRID_OFFSET-TP_WATER_GRID_OFFSET ||
       (uintptr_t)oil->original[1]-(uintptr_t)water->original[1]!=TP_OIL_FACE_OFFSET-TP_WATER_FACE_OFFSET)
        return 0;
    for(unsigned i=0;i<51;++i){
        unsigned off=i*48;
        const uint8_t *grid=oil->grid+off, *low=oil->face+off, *high=low+51*48;
        if(memcmp(low+4,water->grid+off+4,4) || memcmp(high+4,grid+4,4) ||
           memcmp(low+44,grid+44,4) || memcmp(high+44,grid+44,4))return 0;
    }
    return 1;
}

typedef struct {
    unsigned valid,frame,request;
    tp_water_vertex real[TP_WATER_TOP_N];
} tp_oil_history;
enum {TP_OIL_NO_PAIR=0, TP_OIL_STILL=1, TP_OIL_MOVING=2};

/* 033858: all 326 live uploads used the same fixed XZ lattice, oil
 * colour (.2,.1,.06) and alpha in [0,.8]. Interpolate only the verified
 * changing channels. The pigment, padding and homogeneous fields always
 * come straight from the original. Same Y arithmetic as tp_water_half. */
static inline int tp_oil_half(tp_oil_history *prev,const tp_oil_surface_tag *t,
                              unsigned n,const void *input,void *dst,float y[3]){
    if(!input || !dst || !t || t->kind!=TP_OIL_MESH || t->part>1 ||
       !t->request || t->captured!=t->request-1 ||
       n!=(t->part?TP_WATER_FRONT_N:TP_WATER_TOP_N))return TP_OIL_NO_PAIR;
    const uint8_t *bytes=(const uint8_t*)input;
    int duplicate=prev->valid && (prev->frame==t->frame || prev->request==t->request);
    int pair=prev->valid && prev->frame+1==t->frame && prev->request+1==t->request;
    int visible=0,changed=0;
    prev->valid=0;
    if(duplicate)return TP_OIL_NO_PAIR;
    for(unsigned i=0;i<n;++i){
        tp_water_vertex b;
        memcpy(&b,bytes+i*sizeof(b),sizeof(b));
        if(!(b.rgba[0]==.2f && b.rgba[1]==.1f && b.rgba[2]==.06f &&
             b.rgba[3]>=0.f && b.rgba[3]<=.801f &&
             b.p[0]>=-2.51f && b.p[0]<2.62f && b.p[1]>=-1.f && b.p[1]<20.f &&
             b.p[2]>=-1.51f && b.p[2]<=.251f && b.p[3]==1.f && b.normal[3]==1.f))
            return TP_OIL_NO_PAIR;
        if(i==n/2 && !(b.p[0]>.054f && b.p[0]<.056f &&
                      b.p[2]==(t->part?.25f:-.625f)))return TP_OIL_NO_PAIR;
        for(unsigned j=0;j<3;++j)
            if(!(b.normal[j]>=-1.01f && b.normal[j]<=1.01f))return TP_OIL_NO_PAIR;
        if(!pair)continue;
        const tp_water_vertex *a=&prev->real[i];
        if(a->p[0]!=b.p[0] || a->p[2]!=b.p[2] ||
           a->p[1]>b.p[1]+1.25f || b.p[1]>a->p[1]+1.25f)pair=0;
        visible|=a->rgba[3]>0.f || b.rgba[3]>0.f;
        changed|=a->p[1]!=b.p[1] || a->rgba[3]!=b.rgba[3] ||
                 memcmp(a->normal,b.normal,3*sizeof(float))!=0;
    }
    if(pair && visible && changed){
        for(unsigned i=0;i<n;++i){
            tp_water_vertex v;
            memcpy(&v,bytes+i*sizeof(v),sizeof(v));
            const tp_water_vertex *a=&prev->real[i];
            if(y && i==50+t->part){
                y[0]=a->p[1];
                y[2]=v.p[1];
                y[1]=.5f*(y[0]+y[2]);
            }
            v.p[1]=.5f*(a->p[1]+v.p[1]);
            for(unsigned j=0;j<3;++j)v.normal[j]=.5f*(a->normal[j]+v.normal[j]);
            v.rgba[3]=.5f*(a->rgba[3]+v.rgba[3]);
            memcpy((uint8_t*)dst+i*sizeof(v),&v,sizeof(v));
        }
    }
    memcpy(prev->real,input,n*sizeof(*prev->real));
    prev->frame=t->frame;
    prev->request=t->request;
    prev->valid=1;
    return !pair || !visible ? TP_OIL_NO_PAIR : changed ? TP_OIL_MOVING : TP_OIL_STILL;
}
