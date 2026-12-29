#pragma once
/* Stage 1: a seated character enters with a rolling chair. 014720 has
 * 107 identical colour/depth streams and the shadow stream contains
 * additional vertices still outside the camera. All are already in world
 * space. The ordinary local-motion test cannot follow the initial sweep. */
static int tp_seated_skin;
#define TP_SEATED_TAG 0x80000000u
static inline int tp_seated_stream(u32 index,u32 tex,u32 z,u64 shader){
    if(!tp_seated_skin || (tex!=0x00239e00 && tex!=0x00179e00))return 0;
    const tp_pose_set *s=&tp_history[index];
    if(!s->count || s->entries[0].depth!=0x08d39000 || s->entries[0].tex!=0x0b4ce000 ||
       s->entries[0].shader!=UINT64_C(0x9a132be93c06f985))return 0;
    return (z==0x06a59000 && shader==UINT64_C(0x44e0e3086ab0948f)) ||
           ((z==0x08d39000 || z==0x07439000) && shader==UINT64_C(0x9a132be93c06f985));
}
static inline u32 tp_skin_bucket(const tp_skin_vertex *v,u32 z){
    return ((v->uv[0]*0x9e3779b1u) ^ (v->uv[1]*0x7feb352du) ^
            (v->material*0x846ca68bu) ^ (z*0x51e2577du))>>16;
}
/* Accept only one previous world position for an exact UV across the
 * ordinary pass and its complementary visibility pass. Shared UVs on
 * the chair require the previously verified rigid translation. */
static const tp_skin_vertex *tp_seated_prior(const tp_skin_frame *prev,
        const tp_skin_vertex *v,const float *translation,unsigned *locked){
    const tp_skin_vertex *hit=NULL,*unique=NULL;
    int shared=0;
    for(int pass=0;pass<2;pass++){
        u32 z=v->depth;
        if(pass){
            /* Stage 3 pedestrian pieces can be culled from the camera
             * but still seen by the light, or the reverse. */
            u32 tag=z&TP_SEATED_TAG,light=tag?0x07439000:0x07339000;
            z=tag|((z&~TP_SEATED_TAG)==light?0x08d39000:light);
        }
        u32 key=tp_skin_bucket(v,z);
        /* This unique-UV proof rejects an incomplete chain outright. */
        if(prev->serial[key>>3]>32)return NULL;
        for(u32 j=prev->heads[key];j;j=prev->v[tp_skin_slot(j)].link){
            const tp_skin_vertex *p=&prev->v[tp_skin_slot(j)];
            if(p->depth!=z || p->material!=v->material ||
               p->uv[0]!=v->uv[0] || p->uv[1]!=v->uv[1])continue;
            if(translation){
                if(unique && memcmp(unique->p,p->p,12))shared=1;
                unique=p;
                int known=1;
                for(int a=0;a<3;a++)known&=fabsf((p->p[a]-v->p[a])-translation[a])<.0001f;
                if(!known)continue;
            }
            if(hit && memcmp(hit->p,p->p,12))return NULL;
            hit=p;
        }
    }
    if(translation && unique && !shared){
        float dx=unique->p[0]-v->p[0],dy=unique->p[1]-v->p[1],dz=unique->p[2]-v->p[2];
        if(fabsf(dy)<.0001f && dx*dx+dz*dz<1.44f &&
           fabsf(dx-translation[0])<.0001f && fabsf(dz-translation[2])<.0001f)(*locked)++;
    }
    return hit;
}
static unsigned tp_seated_offsets(const tp_skin_frame *prev,const tp_skin_vertex *v,
                                  u32 n,float (*offsets)[3],float mean[3]){
    float translation[3];
    int chair=v->material==0x00179e00;
    if(chair){
        /* The chair only translates along the floor. Take the first
         * unique UV as a candidate, then verify the full consensus in
         * the same scan that identifies the previous endpoints. */
        u32 i=0;
        for(;i<n;i++){
            const tp_skin_vertex *p=tp_seated_prior(prev,v+i,NULL,NULL);
            if(!p)continue;
            for(int a=0;a<3;a++)translation[a]=p->p[a]-v[i].p[a];
            if(fabsf(translation[1])<.0001f &&
               translation[0]*translation[0]+translation[2]*translation[2]<1.44f)break;
        }
        if(i==n)return 0;
    }
    unsigned pairs=0,locked=0;
    mean[0]=mean[1]=mean[2]=0;
    for(u32 i=0;i<n;i++){
        for(int a=0;a<3;a++)if(!(fabsf(v[i].p[a])<10000.f))return 0;
        offsets[i][0]=1.f;
        const tp_skin_vertex *p=tp_seated_prior(prev,v+i,chair?translation:NULL,&locked);
        if(!p)continue;
        float d2=0;
        for(int a=0;a<3;a++){
            float d=p->p[a]-v[i].p[a];
            d2+=d*d;
            offsets[i][a]=d*.5f;
            mean[a]+=d*.5f;
        }
        if(!(d2<((v->depth&TP_SEATED_TAG)?1.44f:.16f)))return 0;
        pairs++;
    }
    if(pairs*10<n*9 || (chair && (locked<16 || locked*5<n*2)))return 0;
    /* A fast character must move together. Keep the 0.4-unit articulation
     * limit on top of the observed translation, even across culling. */
    if(!chair){
        for(u32 i=0;i<n;i++)if(offsets[i][0]!=1.f){
            float d2=0;
            for(int a=0;a<3;a++){
                float d=offsets[i][a]-mean[a]/pairs;
                d2+=d*d;
            }
            if(!(d2<.04f))return 0;
        }
    }
    return pairs;
}

