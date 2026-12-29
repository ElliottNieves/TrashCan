#pragma once
#include <math.h>
#include <string.h>
#include <stdint.h>
#if (defined(_M_X64) || defined(__SSE2__)) && !defined(TP_POSE_SCALAR)
#include <emmintrin.h>
#define TP_POSE_ROWS_SSE2 1
#endif
#include "pose_cpu.h"
/* A projected rigid mesh has a shared projection in the two endpoints.
 * Factor the relative motion on the right, where that projection cancels.
 * Rotation is the short-arc half angle, never an average of projected pixels. */
static float tp_row_dot(const float *a,const float *b){
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
static int tp_half_pose(float *out,const float *a,const float *b){
    float R[3][4]={0};
#if defined(TP_POSE_ROWS_SSE2)
    __m128 rows[3]={_mm_setzero_ps(),_mm_setzero_ps(),_mm_setzero_ps()};
#endif
    int rotate=0;
    for(int i=0;i<3;i++){
        const float *p=a+4*i,*q=b+4*i;
        float d=tp_row_dot(p,p);
        if(!(d>1.e-10f && d<1.e8f && fabsf(tp_row_dot(q,q)/d-1.f)<.02f))return 0;
        for(int j=0;j<3;j++)if(p[j]!=q[j])rotate=1;
#if defined(TP_POSE_ROWS_SSE2)
        /* Three independent columns share a row denominator. Keep
         * the scalar multiply, division and addition order. */
        if(!tp_legacy_pose_cpu){
            const __m128 v=_mm_set_ps(0.f,q[2],q[1],q[0]);
            for(int j=0;j<3;j++)rows[j]=_mm_add_ps(rows[j],
                _mm_div_ps(_mm_mul_ps(_mm_set1_ps(p[j]),v),_mm_set1_ps(d)));
            continue;
        }
#endif
        for(int j=0;j<3;j++){
            for(int k=0;k<3;k++)R[j][k]+=p[j]*q[k]/d;
        }
    }
    if(rotate){
#if defined(TP_POSE_ROWS_SSE2)
        if(!tp_legacy_pose_cpu)
            for(int i=0;i<3;i++)_mm_storeu_ps(R[i],rows[i]);
#endif
        for(int i=0;i<3;i++)for(int j=0;j<=i;j++)
            if(!(fabsf(tp_row_dot(R[i],R[j])-(i==j))<.006f))return 0;
        const float w=sqrtf(.25f*(1+R[0][0]+R[1][1]+R[2][2]));
        if(!(w>.78f && w<=1.003f))return 0;
        const float x=(R[2][1]-R[1][2])/(4*w),y=(R[0][2]-R[2][0])/(4*w),z=(R[1][0]-R[0][1])/(4*w);
        const float S[3][3]={{0,-z,y},{z,0,-x},{-y,x,0}};
#if defined(TP_POSE_ROWS_SSE2)
        if(!tp_legacy_pose_cpu){
            /* The half rotation is shared by all four projected rows. */
            __m128 H[3];
            for(int k=0;k<3;k++){
                float row[4]={0};
                for(int c=0;c<3;c++)row[c]=(k==c)+S[k][c]-tp_row_dot(S[k],S[c])/(1+w);
                H[k]=_mm_loadu_ps(row);
            }
            for(int r=0;r<4;r++){
                __m128 v=_mm_setzero_ps();
                for(int k=0;k<3;k++)v=_mm_add_ps(v,_mm_mul_ps(_mm_set1_ps(a[r*4+k]),H[k]));
                memcpy(out+4*r,&v,3*sizeof(float));
            }
        }else
#endif
        for(int r=0;r<4;r++)for(int c=0;c<3;c++){
            float m=0;
            for(int k=0;k<3;k++){
                const float h=(k==c)+S[k][c]-tp_row_dot(S[k],S[c])/(1+w);
                m+=a[r*4+k]*h;
            }
            out[4*r+c]=m;
        }
    }else memcpy(out,b,16*sizeof(float));
    for(int r=3;r<16;r+=4)out[r]=.5f*(a[r]+b[r]);
    return 1;
}
/* For the Stage 1 rigid material the next two matrices encode matching
 * model and normal bases. Only accept proper unit rotations. A component
 * average shortens the normals between poses, even for an unscaled mesh. */
static int tp_rigid_basis(const float *m){
    for(int r=0;r<3;r++){
        const float *v=m+4*r;
        if(memcmp(v,v+16,3*sizeof(float)) || v[19]!=0.f ||
           !(fabsf(v[3])<100000.f))return 0;
        for(int j=0;j<=r;j++)
            if(!(fabsf(tp_row_dot(v,m+4*j)-(r==j))<.0001f))return 0;
    }
    if(m[12]!=0 || m[13]!=0 || m[14]!=0 || m[15]!=1 ||
       m[28]!=0 || m[29]!=0 || m[30]!=0 || m[31]!=1)return 0;
    return m[0]*(m[5]*m[10]-m[6]*m[9])-m[1]*(m[4]*m[10]-m[6]*m[8])+
           m[2]*(m[4]*m[9]-m[5]*m[8])>.999f;
}
static inline void tp_rigid_lighting(float *out,const float *a,const float *b,
                                     uint64_t shader){
    if(shader!=UINT64_C(0xc121a02fd0c6817f) || !memcmp(a+32,b+32,64) ||
       !tp_rigid_basis(a+16) || !tp_rigid_basis(b+16))return;
    float half[16];
    if(!tp_half_pose(half,a+16,b+16))return;
    for(int r=0;r<12;r+=4){
        memcpy(out+16+r,half+r,3*sizeof(float));
        memcpy(out+32+r,half+r,3*sizeof(float));
    }
}
/* Compare in local units. Both the light camera and the main camera emit
 * scaled orthogonal rows. The visible triangle count can change each tick. */
static inline int tp_distance_scale(const float *b,float den[3]){
    for(int i=0;i<3;i++){
        den[i]=tp_row_dot(b+4*i,b+4*i);
        if(!(den[i]>1.e-10f && den[i]<1.e8f))return 0;
    }
    return 1;
}
/* Denominators are common to every candidate for this draw. Keep the
 * original division and summation order to preserve near-tie decisions. */
static inline float tp_scaled_distance(const float *a,const float *b,const float den[3]){
#if defined(TP_POSE_ROWS_SSE2)
    if(!tp_legacy_pose_cpu){
        /* Transpose independent rows. The zero lane has divisor one.
         * Preserve the scalar order both within each row and across
         * rows so equal distances and near ties remain unchanged. */
        __m128 x=_mm_sub_ps(_mm_loadu_ps(a),_mm_loadu_ps(b));
        __m128 y=_mm_sub_ps(_mm_loadu_ps(a+4),_mm_loadu_ps(b+4));
        __m128 z=_mm_sub_ps(_mm_loadu_ps(a+8),_mm_loadu_ps(b+8));
        __m128 t=_mm_setzero_ps();
        _MM_TRANSPOSE4_PS(x,y,z,t);
        const __m128 q=_mm_set1_ps(.25f);
        __m128 v=_mm_mul_ps(t,t);
        v=_mm_add_ps(v,_mm_mul_ps(_mm_mul_ps(q,x),x));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_mul_ps(q,y),y));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_mul_ps(q,z),z));
        v=_mm_div_ps(v,_mm_set_ps(1.f,den[2],den[1],den[0]));
        return _mm_cvtss_f32(v)+_mm_cvtss_f32(_mm_shuffle_ps(v,v,0x55))+
            _mm_cvtss_f32(_mm_shuffle_ps(v,v,0xaa));
    }
#endif
    float cost=0;
    for(int i=0;i<12;i+=4){
        float t=a[i+3]-b[i+3],v=t*t;
        for(int j=i;j<i+3;j++){
            float delta=a[j]-b[j];v+=.25f*delta*delta;
        }
        cost+=v/den[i/4];
    }
    return cost;
}
static inline float tp_distance(const float *a,const float *b){
    float den[3];
    return tp_distance_scale(b,den)?tp_scaled_distance(a,b,den):1.e9f;
}

