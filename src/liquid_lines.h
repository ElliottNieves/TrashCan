#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

/* CKinshi, the decomposition filaments. Unrelated to the water points.
 * The observed shader projects xyz with c256..259 and passes attribute 3
 * unchanged. Preserve endpoint depth, colour and perspective interpolation
 * while giving D3D12 a pair of triangles per visible segment. */
typedef struct { float p[4],rgba[4]; } tp_kinshi_vertex;
enum { TP_KINSHI_REFS=256, TP_KINSHI_CAP=TP_KINSHI_REFS*3 };
static inline int tp_kinshi_rgba(const float *col){
    // 0x12b0bc and 0x12b128 scale the guest's 231:0:223 magenta.
    // During burn, 0x19b264 and 0x19b2e4 move both colours 10% toward
    // (1,1,1,0), from 0x51d240. Subtract green to compare the remaining
    // magenta contribution. The FP saturates after rasterization.
    float g=col[1];
    return g>=0 && g<=1 && col[3]>=0 && col[3]<=1 &&
           fabsf((g+col[3])-1.f)<.0001f && fabsf(col[0])<=2 &&
           fabsf((col[0]-g)*(223.f/231.f)-(col[2]-g))<.0001f;
}
static inline double tp_kinshi_dp(const float *a,const float *b){
    return (double)a[0]*b[0]+(double)a[1]*b[1]+(double)a[2]*b[2]+a[3];
}
static inline int tp_kinshi_expand(const void *src,const void *constants,
                                    float sx,float sy,unsigned width,int reverse,
                                    tp_kinshi_vertex out[TP_KINSHI_CAP]){
    float c[4][4];
    memcpy(c,constants,sizeof(c));
    if(!(sx==480.f && sy==-270.f) || (width!=8 && width!=12))return -1;
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)
        if(!(fabsf(c[i][j])<10000.f))return -1;
    // The dual basis provides world-space displacements spanning camera X/Y
    // while leaving W constant, including a rotated perspective camera.
    double u[3],v[3],det=0,zu=0,zv=0;
    for(unsigned i=0;i<3;i++){
        unsigned j=(i+1)%3,k=(i+2)%3;
        u[i]=(double)c[1][j]*c[3][k]-(double)c[1][k]*c[3][j];
        v[i]=(double)c[3][j]*c[0][k]-(double)c[3][k]*c[0][j];
        det+=c[0][i]*u[i];zu+=c[2][i]*u[i];zv+=c[2][i]*v[i];
    }
    if(!(fabs(det)>1.e-5 && fabs(zu/det)<1.e-5 && fabs(zv/det)<1.e-5))return -1;
    int n=0,invalid=0;
    for(unsigned i=0;i<TP_KINSHI_REFS;i+=2){
        tp_kinshi_vertex p[2];
        memcpy(p,(const uint8_t*)src+i*sizeof(*p),sizeof(p));
        // The guest writes 1,1,-1000 to disable one slot. Do not connect
        // across culled segments, or turn a degenerate pair into a dot.
        if(p[0].p[2]==-1000.f || p[1].p[2]==-1000.f)continue;
        // 0x19b33c zeroes both alphas and then copies the end position
        // onto the start. Do not reject the remaining live slots.
        if(!memcmp(p[0].p,p[1].p,3*sizeof(float)))continue;
        // A partially retired or clipped pair must not suppress its live
        // neighbours. Keep the original fallback for an unusable batch.
        int bad=0;
        double x[2],y[2],w[2];
        for(unsigned j=0;j<2;j++){
            const float *a=p[j].p,*col=p[j].rgba;
            if(!(a[3]==1 && fabsf(a[0])<100 && fabsf(a[1])<100 && fabsf(a[2])<100 &&
                 tp_kinshi_rgba(col))){bad=1;break;}
            w[j]=tp_kinshi_dp(c[3],a);
            if(!(w[j]>.01)){bad=1;break;}
            x[j]=sx*tp_kinshi_dp(c[0],a)/w[j];
            y[j]=sy*tp_kinshi_dp(c[1],a)/w[j];
        }
        if(bad){invalid=1;continue;}
        double dx=x[1]-x[0],dy=y[1]-y[0],d2=dx*dx+dy*dy;
        if(d2<1.e-12)continue;
        // RSX line width is in eighths of one guest pixel. Scaling the
        // existing viewport expands the strip to the same relative size.
        double k=(reverse?-1.:1.)*width/(16.*sqrt(d2)*det);
        tp_kinshi_vertex corners[4]={p[0],p[0],p[1],p[1]};
        for(unsigned j=0;j<2;j++)for(unsigned t=0;t<3;t++){
            double delta=k*w[j]*(-dy*u[t]/sx+dx*v[t]/sy);
            if(!(fabs(delta)<1.)){bad=1;break;}
            corners[2*j].p[t]=(float)(p[j].p[t]-delta);
            corners[2*j+1].p[t]=(float)(p[j].p[t]+delta);
        }
        if(bad){invalid=1;continue;}
        out[n++]=corners[0];out[n++]=corners[1];out[n++]=corners[2];
        out[n++]=corners[2];out[n++]=corners[1];out[n++]=corners[3];
    }
    return !n && invalid?-1:n;
}
