#pragma once
#include "water_billboard.h"
#include "pose_math.h"

/* The normal pose matcher only processes the bin, shadows and depth.
 * The oil/water filter's point VP uses its own camera. On impact, XY
 * affects clip W. Rebuild the display square under a halfway camera,
 * without touching any original vertices or the guest's matrices. */
static inline int tp_drop_tilted(const float *m) {
    return m[8]!=0 || m[9]!=0 || m[12]!=0 || m[13]!=0;
}
static inline int tp_drop_camera(float half[16],const float *prev,const float *now){
    /* The validated four-row camera has a unit W basis parallel to depth.
     * Reject projection changes, cuts and non-finite constants. */
    for(int i=0;i<16;++i)
        if(!(fabsf(now[i]-prev[i])<((i&3)==3?4.f:.5f)))return 0;
    for(int p=0;p<2;++p){
        const float *m=p?now:prev;
        if(!(fabsf(tp_water_dot(m+12,m+12)-1.f)<.001f &&
             tp_water_dot(m+8,m+12)>0.f && m[15]>1.f && m[15]<1000.f))return 0;
    }
    if(!memcmp(prev,now,16*sizeof(float))){
        memcpy(half,now,16*sizeof(float));
        return 1;
    }
    return tp_half_pose(half,prev,now);
}

static inline unsigned tp_drop_quads(tp_water_point out[1536],const void *points,
                        const float m[16],float sx,float sy,int ccw,
                        const tp_water_point_history *history,tp_water_point mid[1536],
                        unsigned *moves,float half[16],int *camera){
    *camera=0;
    const tp_water_point *prev=history?history->positions:NULL;
    if(!prev || (!tp_drop_tilted(m) && !tp_drop_tilted(history->matrix)))
        return tp_water_pose_quads(out,points,m,sx,sy,ccw,prev,mid,moves);
    unsigned n=tp_water_quads(out,points,m,sx,sy,ccw);
    if(!n || !tp_drop_camera(half,history->matrix,m))return n;
    tp_water_point centers[256];
    memcpy(centers,points,sizeof(centers));
    unsigned moved=0,matched=0;
    for(unsigned i=0;i<256;++i){
        float *p=centers[i].p;
        if(p[1]<=-9999.f)continue;
        float w=tp_water_dot(m+12,p)+m[15];
        float x=tp_water_dot(m,p)+m[3],y=tp_water_dot(m+4,p)+m[7];
        if(!(w>0.f && w<1000.f && fabsf(x)<=w && fabsf(y)<=w)){
            /* Preserve exactly the visible slot set and order. */
            p[1]=-10000.f;
            continue;
        }
        float dx=prev[i].p[0]-p[0],dy=prev[i].p[1]-p[1];
        if(prev[i].p[2]!=-.75f || p[2]!=-.75f || !(dx*dx+dy*dy<1.44f))continue;
        ++matched;
        if(dx==0 && dy==0)continue;
        ++moved;
        p[0]+=.5f*dx;
        p[1]+=.5f*dy;
    }
    /* Preserve the real slot count on screen-edge crossings. Only the
     * secondary image may replace an excluded centre with a degenerate
     * quad. Invalid projections still retain both original bindings. */
    if(!matched || tp_water_emit_quads(mid,centers,half,sx,sy,ccw,NULL,NULL,NULL,1)!=n)return n;
    *camera=memcmp(half,m,16*sizeof(float))!=0;
    *moves=moved;
    return n;
}
