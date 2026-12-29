#pragma once
/* Project the actual surface through the camera used by this image.
 * The 51 x 17 top grid is indexed by strip, with X contiguous from the
 * third row on. Droplets occupy z=-.75, one seventh of the distance
 * between rows 9 and 10. Reject another grid, oil, or an empty bin.
 * 20 floats fit the 80 spare bytes of a 512-byte composite CBV. */
#include "water_motion.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
typedef struct {float x,step,fade,scale,y[16];} hk_waterline;
_Static_assert(sizeof(hk_waterline)==80,"waterline CB layout");
static inline float hk_water_project(const float *m,float x,float y){
    return m[0]*x+m[1]*y+m[2]*(-.75f)+m[3];
}
static int hk_water_project_line(hk_waterline *dest,const void *data,
                                 const float *camera,unsigned scale){
    if(!data || !camera || (scale!=4 && scale!=2))return 0;
    const unsigned char *bytes=data;
    tp_water_vertex mid;
    memcpy(&mid,bytes+433*sizeof(mid),sizeof(mid));
    if(!tp_water_marker(mid,TP_WATER_TOP_N))return 0;
    float px[51],py[51],opacity=0;
    for(int i=0;i<51;i++){
        tp_water_vertex a,b;
        memcpy(&a,bytes+(459+i)*sizeof(a),sizeof(a));
        memcpy(&b,bytes+(510+i)*sizeof(b),sizeof(b));
        if(!(fabsf(a.p[0]-(-2.5f+.1022f*i))<.0001f && a.p[0]==b.p[0] &&
             a.p[2]==-.734375f && b.p[2]==-.84375f && a.p[1]>=-1 && a.p[1]<20 &&
             b.p[1]>=-1 && b.p[1]<20 && a.rgba[3]>=0 && a.rgba[3]<.401f))return 0;
        float x=a.p[0],y=a.p[1]+(b.p[1]-a.p[1])*(1.f/7.f);
        float w=hk_water_project(camera+12,x,y);
        if(!(w>1 && w<1000))return 0;
        if(y>.4f && a.rgba[3]>opacity)opacity=a.rgba[3];
        px[i]=(1+hk_water_project(camera,x,y)/w)*(480.f*scale);
        py[i]=(1-hk_water_project(camera+4,x,y)/w)*(270.f*scale);
        if(!(fabsf(px[i])<4e4f && fabsf(py[i])<4e4f &&
             (!i || px[i]-px[i-1]>.25f)))return 0;
    }
    if(opacity<=0)return 0;
    dest->x=px[0];
    dest->step=15.f/(px[50]-px[0]);
    dest->fade=.75f*fminf(1,opacity/.4f);
    dest->scale=(float)scale;
    int k=1;
    for(int i=0;i<16;i++){
        const float x=px[0]+i/dest->step;
        while(k<50 && x>px[k])++k;
        dest->y[i]=py[k-1]+(py[k]-py[k-1])*((x-px[k-1])/(px[k]-px[k-1]));
    }
    return 1;
}

/* Grow only the local shader declaration within the existing rounded
 * allocation. No user texture, constant, sampler, or discard is replaced.
 * The air side retains its original brightness outside a 1.5 pixel band.
 * Submerged drops keep at least 25% of their authored opacity. */
static int hk_waterline_source(char *out,size_t cap,const char *edge){
    const char *field=strstr(edge,"    float4 fp_alpha;");
    const char *tail=strstr(edge,"    return _out;");
    if(!field || !tail || tail<field || strstr(tail+1,"    return _out;"))return 0;
    const char *next=field+strlen("    float4 fp_alpha;");
    int n=snprintf(out,cap,
        "%.*s"
        "    float4 fp_alpha;\n    float4 waterDomain;\n    float4 wave[4];\n"
        "%.*s"
        "    float t=(input.position.x-waterDomain.x)*waterDomain.y;\n"
        "    [branch] if(waterDomain.z>0 && t>=0 && t<=15) {\n"
        "        uint i=min((uint)t,14u), j=i+1;\n"
        "        float surface=lerp(wave[i/4][i%%4],wave[j/4][j%%4],t-i);\n"
        "        float depth=(input.position.y-surface)/max(waterDomain.w,1.0);\n"
        "        float rim=saturate(min(t,15.0-t)*4.0);\n"
        "        _out.t0.a*=1.0-waterDomain.z*rim*smoothstep(-1.5,7.5,depth);\n"
        "    }\n%s",
        (int)(field-edge),edge,(int)(tail-next),next,tail);
    return n>0 && (size_t)n<cap?n:0;
}
