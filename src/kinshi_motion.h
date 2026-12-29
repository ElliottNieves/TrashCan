#pragma once
#include "liquid_lines.h"

// CKinshi sends fixed groups of 128 pairs. Track original endpoint slots,
// never the compacted triangle index. Dead slots may appear anywhere.
enum { TP_KINSHI_GROUPS=32 };
typedef struct {
    unsigned frame,request;
    tp_kinshi_vertex endpoints[TP_KINSHI_REFS];
} tp_kinshi_group;

// Only inspect positions here. Inactive groups dominate even in scenes
// without a decomposition ball. Keep any distinct, enabled pair for the
// full projector, including a single growing tip in the very last slot.
static inline int tp_kinshi_dormant(const void *src){
    const uint8_t *p=(const uint8_t*)src;
    for(unsigned i=0;i<TP_KINSHI_REFS;i+=2,p+=2*sizeof(tp_kinshi_vertex)){
        const uint8_t *q=p+sizeof(tp_kinshi_vertex);
        float az,bz;
        memcpy(&az,p+8,4);
        memcpy(&bz,q+8,4);
        if(az!=-1000.f && bz!=-1000.f && memcmp(p,q,12))return 0;
    }
    return 1;
}

static inline int tp_kinshi_half(tp_kinshi_vertex *out,const tp_kinshi_vertex *a,
                                 const tp_kinshi_vertex *b){
    if(!memcmp(b[0].p,b[1].p,3*sizeof(float)) ||
       !memcmp(a[0].p,a[1].p,3*sizeof(float)))return 0;
    float direction=0;
    int changed=0;
    for(int j=0;j<2;j++){
        if(a[j].p[2]==-1000.f || b[j].p[2]==-1000.f ||
           a[j].p[3]!=1 || b[j].p[3]!=1 ||
           !tp_kinshi_rgba(a[j].rgba) || !tp_kinshi_rgba(b[j].rgba))return 0;
        float dist=0;
        for(int k=0;k<3;k++){
            float delta=a[j].p[k]-b[j].p[k];
            dist+=delta*delta;
        }
        // A jump or an alpha reset can be a new spore using the same slot.
        if(!(dist<.04f) || b[j].rgba[3]>a[j].rgba[3]+.0001f ||
           b[j].rgba[3]<a[j].rgba[3]-.101f)return 0;
        changed|=memcmp(a+j,b+j,sizeof(*b))!=0;
    }
    if(!changed)return 0;
    for(int k=0;k<3;k++)
        direction+=(a[1].p[k]-a[0].p[k])*(b[1].p[k]-b[0].p[k]);
    if(!(direction>0))return 0;
    for(int j=0;j<2;j++)for(int k=0;k<4;k++){
        out[j].p[k]=(a[j].p[k]+b[j].p[k])*.5f;
        out[j].rgba[k]=(a[j].rgba[k]+b[j].rgba[k])*.5f;
    }
    return 1;
}

static inline int tp_kinshi_update(tp_kinshi_group *group,unsigned frame,unsigned request,
                                   const void *src,tp_kinshi_vertex *mid){
    const int adjacent=group->frame && request==group->request+1 &&
                         (frame==group->frame+1 || frame==group->frame+2);
    group->frame=frame;
    group->request=request;
    const uint8_t *raw=(const uint8_t*)src;
    int changes=0;
    for(unsigned i=0;i<TP_KINSHI_REFS;i+=2){
        tp_kinshi_vertex now[2];
        memcpy(now,raw+i*sizeof(*now),sizeof(now));
        if(adjacent && tp_kinshi_half(mid+i,group->endpoints+i,now))++changes;
        else memcpy(mid+i,now,sizeof(now));
        memcpy(group->endpoints+i,now,sizeof(now));
    }
    return changes;
}
