#pragma once
/* Rolls, sacks, clouds and phones are submitted as world-space deformed surfaces rather than
 * moving model matrices. The material can occur in the preview, in flight
 * and already in the pile at once. Bind one previous draw at a time and
 * never search for individual vertices across different items. */
#define TP_SACK_VERTICES 512
#define TP_SACK_STORAGE 1024
#define TP_SACK_DRAWS 8
typedef struct {
    u32 uv[2];
    float p[3];
    uint16_t next,ambiguous;
} tp_sack_vertex;
typedef struct {
    tp_sack_vertex *vertices;
    uint16_t heads[128];
    u32 count,claimed,aliases;
} tp_sack_draw;
typedef struct {
    tp_sack_draw draw[3][TP_SACK_DRAWS];
    /* Shared per-pass cap covers eight small drops or two large clouds. */
    tp_sack_vertex storage[3][TP_SACK_STORAGE];
    unsigned count[3],used[3],seen;
} tp_sack_frame;
/* The phone and a sack can be present in the same Stage 3 view.
 * Never let one consume the other's history or vertex storage. */
static tp_sack_frame tp_sacks[2],tp_phones[2];
static int tp_phone_motion;
static int tp_deform_skin;
static void tp_sack_clear(tp_sack_frame *history,unsigned index,int reset){
    tp_sack_frame *current=&history[index];
    current->seen=0;
    memset(current->count,0,sizeof(current->count));
    memset(current->used,0,sizeof(current->used));
    if(reset)history[1-index].seen=0;
}
static unsigned tp_sack_key(const tp_sack_vertex *v){
    return ((v->uv[0]*0x9e3779b1u)^(v->uv[1]*0x7feb352du))>>25;
}
static const tp_sack_vertex *tp_sack_find(const tp_sack_draw *src,const tp_sack_vertex *v){
    for(unsigned j=src->heads[tp_sack_key(v)];j;j=src->vertices[j-1].next){
        const tp_sack_vertex *p=src->vertices+j-1;
        if(p->uv[0]==v->uv[0] && p->uv[1]==v->uv[1])return p;
    }
    return NULL;
}
#include "pose_phone_shape.h"
static void tp_sack_next(unsigned index,int reset){
    tp_sack_clear(tp_sacks,index,reset);
    if(tp_phone_motion){
        tp_phone_shape_next(&tp_phones[1-index],reset);
        tp_sack_clear(tp_phones,index,reset);
    }else tp_phone_shape_ready=0;
}
static int tp_sack_record_min(tp_sack_draw *d,const u8 *data,u32 n,u32 stride,int uvslot,
                              int roll,int cloud,unsigned min_percent){
    memset(d->heads,0,sizeof(d->heads));
    d->count=d->claimed=d->aliases=0;
    unsigned distinct=0;
    for(u32 i=0;i<n;i++){
        tp_sack_vertex *v=d->vertices+i;
        memcpy(v->p,data+stride*i,12);
        memcpy(v->uv,data+stride*i+uvslot*16,8);
        for(int a=0;a<3;a++)if(!(fabsf(v->p[a])<10000.f))return 0;
        v->ambiguous=0;
        const tp_sack_vertex *dup=tp_sack_find(d,v);
        if(dup){
            /* A roll reuses one UV along both edges. Neither position
             * can establish a match. Count these towards the 10% miss
             * limit, including when the duplicate is on the old frame. */
            if(memcmp(dup->p,v->p,12)){
                if(!roll && !cloud)return 0;
                d->vertices[dup-d->vertices].ambiguous=1;
                d->aliases=1;
                v->ambiguous=1;
            }
            if(!cloud || !v->ambiguous)continue;
        }
        unsigned k=tp_sack_key(v);
        v->next=d->heads[k];
        d->heads[k]=(uint16_t)(i+1);
        if(!dup)distinct++;
    }
    if(distinct*100<n*min_percent)return 0;
    d->count=n;
    return 1;
}
static int tp_sack_record(tp_sack_draw *d,const u8 *data,u32 n,u32 stride,int uvslot,int roll,int cloud){
    return tp_sack_record_min(d,data,n,stride,uvslot,roll,cloud,cloud?60u:75u);
}
typedef struct {
    float delta[TP_SACK_VERTICES][3],mean[3];
    unsigned pairs;
} tp_sack_step;
/* The Stage 5 cloud has mirrored UVs. Infer one translation from the
 * unique UVs, revisit ambiguous UVs only inside that motion cluster,
 * and reject when two distinct vertices would both be plausible. */
static int tp_cloud_compare(const tp_sack_draw *now,const tp_sack_draw *prev,tp_sack_step *step){
    float mean[3]={0};
    unsigned witnesses=0;
    for(unsigned i=0;i<now->count;i++){
        const tp_sack_vertex *v=&now->vertices[i],*p=tp_sack_find(prev,v);
        if(!p || p->ambiguous || tp_sack_find(now,v)->ambiguous)continue;
        float d2=0;
        for(int a=0;a<3;a++){float d=p->p[a]-v->p[a];d2+=d*d;mean[a]+=d;}
        if(!(d2<1.44f))return 0;
        witnesses++;
    }
    if(witnesses<20 || witnesses*5<now->count)return 0;
    for(int a=0;a<3;a++)mean[a]/=witnesses;
    int fast=mean[1]>.3f && fabsf(mean[0])<.15f && fabsf(mean[2])<.15f;
    step->pairs=0;
    memset(step->mean,0,sizeof(step->mean));
    for(unsigned i=0;i<now->count;i++){
        const tp_sack_vertex *v=&now->vertices[i],*hit=NULL;
        float best=.0225f,second=1.f;
        step->delta[i][0]=1.f;
        for(unsigned j=prev->heads[tp_sack_key(v)];j;j=prev->vertices[j-1].next){
            const tp_sack_vertex *p=prev->vertices+j-1;
            if(p->uv[0]!=v->uv[0] || p->uv[1]!=v->uv[1])continue;
            float d2=0,error=0;
            for(int a=0;a<3;a++){
                float d=p->p[a]-v->p[a];
                d2+=d*d;
                float e=d-mean[a];
                error+=e*e;
            }
            if(!(d2<(fast?1.44f:.16f)))continue;
            if(error<best){second=hit?best:second;best=error;hit=p;}
            else if(error<second)second=error;
        }
        if(!hit || second<4.f*best+.0004f)continue;
        for(int a=0;a<3;a++){
            float d=(hit->p[a]-v->p[a])*.5f;
            step->delta[i][a]=d;
            step->mean[a]+=d;
        }
        step->pairs++;
    }
    if(step->pairs*10<now->count*9)return 0;
    for(int a=0;a<3;a++)step->mean[a]/=step->pairs;
    return 1;
}
static int tp_sack_compare(const tp_sack_draw *now,const tp_sack_draw *prev,tp_sack_step *step){
    float low[3]={2.f,2.f,2.f},high[3]={-2.f,-2.f,-2.f};
    step->pairs=0;
    memset(step->mean,0,sizeof(step->mean));
    int fast=0;
    for(u32 i=0;i<now->count;i++){
        const tp_sack_vertex *v=now->vertices+i,*p=tp_sack_find(prev,v);
        step->delta[i][0]=1.f;
        if(!p || p->ambiguous || (now->aliases && tp_sack_find(now,v)->ambiguous))continue;
        step->pairs++;
        float d2=0;
        for(int a=0;a<3;a++){
            float d=p->p[a]-v->p[a];
            if(d<low[a])low[a]=d;
            if(d>high[a])high[a]=d;
            d2+=d*d;
            step->mean[a]+=d*.5f;
            step->delta[i][a]=d*.5f;
        }
        if(!(d2<1.44f))return 0;
        fast|=d2>=.16f;
    }
    if(step->pairs*10<now->count*9)return 0;
    for(int a=0;a<3;a++){
        step->mean[a]/=step->pairs;
        if(high[a]-low[a]>(fast?.2f:.4f))return 0;
    }
    /* The only verified fast movement is a nearly vertical downward
     * fall. A new spawn jumps from the top right and must not match. */
    if(fast && (low[1]<.3f || low[0]<-.16f || low[2]<-.16f ||
                high[0]>.16f || high[2]>.16f))return 0;
    return 1;
}
#include "pose_contact.h"
static __declspec(noinline) int tp_sack_mesh(u32 index,u32 tex,u32 z,u64 shader,const u8 *data,
                        u32 n,u32 stride,int uvslot,u8 *dst){
    const tp_pose_set *scene=&tp_history[index];
    int phone=tex==0x00aef500,roll=tex==0x0b940000,cloud=tex==0x0a9ae000;
    if(phone){
        /* The base, receiver and cable are already in world space.
         * Require the stage camera on both main passes. Keep strict UV
         * uniqueness here so a cracked model cannot inherit the intact
         * model's pose through a texture shared by the two variants. */
        if(!tp_phone_motion || scene->count<2 || scene->count>=4096)return 0;
        const tp_observed *d=&scene->entries[scene->count-1];
        if(d->tex!=tex || d->shader!=shader || d->depth!=z ||
           (z!=0x07339000 && memcmp(d->m,scene->entries[0].m,64)))return 0;
    }
    if(!scene->count || n<24 || n>((cloud||phone)?TP_SACK_VERTICES:128u) ||
       scene->entries[0].depth!=0x08d39000 ||
       scene->entries[0].tex!=(roll?0x0b114000u:cloud?0x0a46c000u:0x0247e100u) ||
       scene->entries[0].shader!=UINT64_C(0x9a132be93c06f985))return 0;
    unsigned pass;
    int compact=roll || cloud || phone;
    u64 program=compact?UINT64_C(0xc121a02fd0c6817f):UINT64_C(0xb2729beb46a44e98);
    if(z==0x06a59000 && shader==program && stride==(compact?48u:64u) && uvslot==2)pass=0;
    else if((z==0x08d39000 || z==(roll?0x07439000u:0x07339000u)) && shader==UINT64_C(0x9a132be93c06f985) &&
            stride==32 && uvslot==1)pass=z==0x08d39000?1:2;
    else return 0;
    tp_sack_frame *history=phone?tp_phones:tp_sacks;
    tp_sack_frame *cur=&history[index],*prev=&history[1-index];
    if(cur->count[pass]>=TP_SACK_DRAWS || cur->used[pass]+n>TP_SACK_STORAGE)return 0;
    tp_sack_draw *d=&cur->draw[pass][cur->count[pass]];
    d->vertices=&cur->storage[pass][cur->used[pass]];
    if(!tp_sack_record(d,data,n,stride,uvslot,roll,cloud))return 0;
    cur->count[pass]++;
    cur->used[pass]+=n;
    if(pass==0)cur->seen=tex;
    if(prev->seen!=tex)return 0;
    tp_sack_step steps[2];
    tp_sack_draw *hit=NULL;
    for(unsigned j=0;j<prev->count[pass];j++){
        tp_sack_draw *p=&prev->draw[pass][j];
        tp_sack_step *step=&steps[hit!=NULL];
        if(cloud?tp_cloud_compare(d,p,step):tp_sack_compare(d,p,step)){
            if(hit || p->claimed)return 0;
            hit=p;
        }
    }
    /* The phone's receiver can turn while its base stops. Never
     * displace a strict match, reuse a prior draw or resolve a tie. */
    if(!hit && phone && !tp_legacy_phone_contact){
        for(int shape=0;shape<=tp_phone_shape_ready && !hit;shape++){
            for(unsigned j=0;j<prev->count[pass];j++){
                tp_sack_draw *p=&prev->draw[pass][j];
                if(tp_contact_compare(d,p,&steps[hit!=NULL],shape)){
                    if(hit || p->claimed)return 0;
                    hit=p;
                }
            }
        }
    }
    if(!hit)return 0;
    hit->claimed=1;
    memcpy(dst,data,(size_t)n*stride);
    for(u32 i=0;i<n;i++){
        const float *p=d->vertices[i].p;
        const float *delta=steps[0].delta[i][0]==1.f?steps[0].mean:steps[0].delta[i];
        float v[3]={p[0]+delta[0],p[1]+delta[1],p[2]+delta[2]};
        memcpy(dst+i*stride,v,12);
    }
    return 1;
}
