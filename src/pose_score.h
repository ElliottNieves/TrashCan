#pragma once
/* The scoreboard digits split into several draws. Two halves of the
 * same drum can round the last projection bit differently. Identify the
 * stationary slot in both views before allowing a near-equal pair.
 * All rendering still uses the original submitted endpoints. */
static int tp_score_motion;
typedef struct {u32 anchor,zpage,zero;} tp_score_sheet;
static const tp_score_sheet *tp_score_stage(u32 anchor){
    static const tp_score_sheet pages[]={
        {0x0247e100,0x00fd1e00,0x044ed700},
        {0x0a6c4000,0x027bb400,0x02c1a000},
        {0x0b4ce000,0x02428600,0x02887200},
        {0x0a46c000,0x02850400,0x02caf000},
        {0x0b114000,0x0234db00,0x027ac700}
    };
    for(unsigned i=0;i<sizeof(pages)/sizeof(pages[0]);i++)
        if(anchor==pages[i].anchor)return &pages[i];
    return NULL;
}
/* A newly visible glyph can share a texture with a neighbour. Its
 * rotation may change but the mechanical drum's axis never translates.
 * Filter candidates before consumption or the error cascades across the row. */
static inline int tp_score_drum(const tp_pose_set *now,const tp_observed *o){
    if(!tp_score_motion || !tp_camera_match || o->depth!=0x06a59000 ||
       o->shader!=UINT64_C(0xc121a02fd0c6817f))return 0;
    const tp_score_sheet *s=tp_score_stage(now->entries[0].tex);
    if(!s || o->tex-s->zero>9u*0xb00 || (o->tex-s->zero)%0xb00)return 0;
    const float *m=o->m+16;
    if(!(fabsf(m[4])<.0001f && fabsf(m[7]-.53f)<.002f))return 0;
    return (m[3]>-6.60f && m[3]<-4.49f && fabsf(m[0]-.819152f)<.0001f &&
            fabsf(m[8]+.573577f)<.0001f) ||
           (m[3]>8.55f && m[3]<9.23f && fabsf(m[0]-.946f)<.001f &&
            fabsf(m[8]-.326f)<.001f);
}
static int tp_score_slot(const tp_score_sheet *s,const tp_observed *o){
    if(o->shader!=UINT64_C(0xc121a02fd0c6817f) || o->depth!=0x06a59000)return 0;
    u32 off=o->tex-s->zero;
    if(off>9u*0xb00 || off%0xb00)return 0;
    const float *m=o->m+16;
    static const float basis[]={.819152f,0,.5735766f,0,0,1,0,.53f,-.5735766f,0,.819152f,0,0,0,0,1};
    for(int i=0;i<16;i++)
        if(i!=3 && i!=11 && !(fabsf(m[i]-basis[i])<.00001f))return 0;
    if(!(m[3]>-6.59f && m[3]<-4.49f))return 0;
    int n=(int)((-4.4935875f-m[3])/.190453f+.5f);
    float x=n ? -4.6838765f-(n-1)*.190453f : -4.4935875f;
    float z=n ? -.8733428f+(n-1)*.1333565f : -1.0065846f;
    return n<=11 && fabsf(m[3]-x)<.0001f && fabsf(m[11]-z)<.0001f ? n+1 : 0;
}
static tp_observed *tp_score_endpoint(tp_pose_set *now,tp_pose_set *prev,const int *links){
    const tp_observed *d=&now->entries[now->count-1];
    int z=d->depth==0x08d39000 && d->shader==UINT64_C(0x9a132be93c06f985);
    if(!z && !(d->depth==0x06a59000 && d->shader==UINT64_C(0xc121a02fd0c6817f)))return NULL;
    const tp_score_sheet *s=tp_score_stage(now->entries[0].tex);
    if(!s || links[0]==links[1] || prev->count<2)return NULL;
    int slot=z ? 0 : tp_score_slot(s,d);
    if(z ? d->tex!=s->zpage : slot==0)return NULL;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(!memcmp(a,b,64))return NULL;
    for(int j=0;j<2;j++){
        if(links[j]<=0 || (unsigned)links[j]>prev->count)return NULL;
        const tp_observed *x=&now->entries[j],*y=&prev->entries[links[j]-1];
        if(x->depth!=0x08d39000 || x->shader!=UINT64_C(0x9a132be93c06f985) ||
           x->tex!=s->anchor || x->tex!=y->tex || x->shader!=y->shader ||
           x->depth!=y->depth || memcmp(x->m,a,64) || memcmp(y->m,b,64))return NULL;
    }
    float key[16];
    if(!tp_project_prior(a,b,d->m,key) || !(fabsf(key[3])<100001.f))return NULL;
    if(!tp_camera_index.ready)tp_camera_prepare(prev);
    int lo=(int)((key[3]-.00005f)*8.f),hi=(int)((key[3]+.00005f)*8.f);
    tp_observed *colour=NULL,*depth=NULL;
    for(int x=lo;x<=hi;x++)
    for(unsigned n=tp_camera_index.range[(u32)x&1023u];n;n=tp_camera_index.next_range[n-1]){
        tp_observed *o=&prev->entries[n-1];
        if(!tp_camera_equal(key,o->m))continue;
        if(o->depth==0x08d39000){
            if(o->tex!=s->zpage)return NULL;
            if(!depth)depth=o;
        }else{
            int k=tp_score_slot(s,o);
            if(!k || (slot && slot!=k) || (!z && o->tex!=d->tex) ||
               (colour && colour->tex!=o->tex))return NULL;
            slot=k;
            if(!colour)colour=o;
        }
    }
    if(!colour || !depth || !tp_camera_equal(colour->m,depth->m))return NULL;
    if(z)return depth;
    /* Require an already linked depth draw at this same endpoint. */
    u32 h=tp_material_bucket(depth->depth,depth->tex,depth->shader);
    for(unsigned n=now->exact[tp_exact_bucket(h,d->m)];n;n=now->next_exact[n-1]){
        const tp_observed *o=&now->entries[n-1];
        int k=links[n-1];
        if(o->depth!=depth->depth || o->tex!=depth->tex || o->shader!=depth->shader ||
           memcmp(d->m,o->m,64) || k<=0 || (unsigned)k>prev->count)continue;
        const tp_observed *old=&prev->entries[k-1];
        if(old->depth==o->depth && old->tex==o->tex && old->shader==o->shader &&
           tp_camera_equal(old->m,colour->m))return colour;
    }
    return NULL;
}
