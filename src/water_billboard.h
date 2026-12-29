#pragma once
/* The observed particle VP consists of four DP3+W rows. No PSIZE
 * assignment or point sprite coordinates. Expand only this program into
 * four-pixel squares, before the standard guest projection. Use camera
 * axes instead of moving the depth. Reject oblique, unrecognised cameras. */
#include <math.h>
#include <string.h>
typedef struct { float p[4]; } tp_water_point;
typedef struct {
    unsigned request;
    float matrix[16];
    tp_water_point positions[256];
} tp_water_point_history;
static inline float tp_water_dot(const float *a, const float *b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
static inline unsigned tp_water_emit_quads(tp_water_point out[1536], const void *points,
                                      const float m[16], float sx, float sy, int ccw,
                                      const tp_water_point *prior, tp_water_point *mid, unsigned *moves,
                                      int preserve_slots) {
    if (!points || !(fabsf(sx)==320.f && fabsf(sy)==180.f)) return 0;
    float axes[2][3];
    for (int a=0;a<2;++a) {
        const float *basis=m+a*4;
        float len2=tp_water_dot(basis,basis);
        if (!(len2>.01f && len2<10000.f)) return 0;
        for (int j=0;j<4;++j)
            if (j!=a && !(fabsf(tp_water_dot(basis,m+j*4))<.0001f)) return 0;
        float factor=2.f/((a?sy:sx)*len2);
        for(int j=0;j<3;++j)axes[a][j]=basis[j]*factor;
    }
    unsigned count=0;
    for (unsigned i=0;i<256;++i) {
        tp_water_point center;
        memcpy(&center,(const unsigned char *)points+i*16,16);
        if (center.p[1] <= -9999.f) continue; /* inactive SPU particles */
        float w=tp_water_dot(m+12,center.p)+m[15];
        float x=tp_water_dot(m,center.p)+m[3];
        float y=tp_water_dot(m+4,center.p)+m[7];
        if (!(w>0.f && w<1000.f && fabsf(x)<=w && fabsf(y)<=w)) {
            if(!preserve_slots)continue;
            /* The display-only list is already culled against the real
             * pose. A centre outside the intermediate view contributes no
             * fragments, but must keep its six vertices in this command.
             * Two zero-area triangles leave every later slot in place. */
            if(!(w>0.f && w<1000.f && isfinite(x) && isfinite(y)))return 0;
            for(unsigned j=0;j<6;++j)out[count++]=center;
            continue;
        }
        tp_water_point corners[4];
        for(unsigned j=0;j<4;++j){
            corners[j]=center;
            for(int k=0;k<3;++k)
                corners[j].p[k]+=w*((j&1 ? axes[0][k]:-axes[0][k])+
                                     (j&2 ? axes[1][k]:-axes[1][k]));
        }
        static const unsigned order[2][6]={{0,1,3,3,2,0},{0,2,3,3,1,0}};
        for(unsigned j=0;j<6;++j)out[count+j]=corners[order[ccw!=0][j]];
        if(prior && mid) {
            float dx=prior[i].p[0]-center.p[0], dy=prior[i].p[1]-center.p[1];
            /* The fixed stream and element index denote one SPU particle.
             * Reject stale offscreen slots, spawns and discontinuities. In
             * the validated camera, world XY has no impact on depth or W. */
            int move=prior[i].p[2]==-.75f && center.p[2]==-.75f &&
                     m[8]==0 && m[9]==0 && m[12]==0 && m[13]==0 &&
                     (dx!=0 || dy!=0) && dx*dx+dy*dy<1.44f;
            if(move)++*moves;
            for(unsigned j=0;j<6;++j) {
                mid[count+j]=out[count+j];
                if(move) {
                    mid[count+j].p[0]+=.5f*dx;
                    mid[count+j].p[1]+=.5f*dy;
                }
            }
        }
        count+=6;
    }
    return count;
}
static inline unsigned tp_water_pose_quads(tp_water_point out[1536], const void *points,
                                      const float m[16], float sx, float sy, int ccw,
                                      const tp_water_point *prior, tp_water_point *mid, unsigned *moves) {
    return tp_water_emit_quads(out,points,m,sx,sy,ccw,prior,mid,moves,0);
}
static inline unsigned tp_water_quads(tp_water_point out[1536], const void *points,
                                      const float m[16], float sx, float sy, int ccw) {
    return tp_water_pose_quads(out,points,m,sx,sy,ccw,NULL,NULL,NULL);
}
