#pragma once
/* A fast camera sweep moves an entire row of similar objects in screen
 * space. Use the paired world views to disambiguate stationary geometry.
 * The projection here is a search key only, never a render transform. */
static int tp_camera_match;
static unsigned tp_camera_matches;
static int tp_sweep_pass(u32 z,u64 s){
    if(z==0x08d39000)return s==UINT64_C(0x9a132be93c06f985);
    if(z!=0x06a59000)return 0;
    return s==UINT64_C(0x44e0e3086ab0948f) ||
           s==UINT64_C(0xc121a02fd0c6817f) || s==UINT64_C(0xb2729beb46a44e98) ||
           s==UINT64_C(0x78437a03618a2949) || s==UINT64_C(0xdc80e67f96a16a40) ||
           s==UINT64_C(0xb0963f6233166ec1) || s==UINT64_C(0x3bb578d87d908902);
}
/* One lazily built index per scene. Unlike the ordinary nearest-pose list
 * these chains include already consumed endpoints. Preserve descending
 * submission order within each bin for equal projections. */
static struct {
    int ready;
    uint16_t range[1024],next_range[4096],colour[2048],next_colour[4096];
} tp_camera_index;
static void tp_camera_prepare(const tp_pose_set *prev){
    memset(tp_camera_index.range,0,sizeof(tp_camera_index.range));
    memset(tp_camera_index.colour,0,sizeof(tp_camera_index.colour));
    for(unsigned i=0;i<prev->count;i++){
        const tp_observed *p=&prev->entries[i];
        if(p->depth==0x06a59000 && p->shader==UINT64_C(0xc121a02fd0c6817f)){
            u32 k=tp_exact_bucket(0,p->m);
            tp_camera_index.next_colour[i]=tp_camera_index.colour[k];
            tp_camera_index.colour[k]=(uint16_t)(i+1);
        }else if(!tp_sweep_pass(p->depth,p->shader))continue;
        /* The input validation in tp_make_pose bounds abs(m[3]) < 100000. */
        u32 k=(u32)(int)(p->m[3]*8.f)&1023u;
        tp_camera_index.next_range[i]=tp_camera_index.range[k];
        tp_camera_index.range[k]=(uint16_t)(i+1);
    }
    tp_camera_index.ready=1;
}

static int tp_project_prior(const float *a,const float *b,const float *m,float *key);
static int tp_camera_key(const tp_pose_set *now,const tp_pose_set *prev,
                         const int *links,const float *m,float *key){
    if(tp_skin_last_actor!=0x0013e900 || now->count<4 || prev->count<3)return 0;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(!memcmp(a,b,64))return 0;
    for(int i=0;i<3;i++){
        int n=links[i];
        if(n<=0 || (unsigned)n>prev->count)return 0;
        for(int j=0;j<i;j++)if(n==links[j])return 0;
        const tp_observed *x=&now->entries[i],*y=&prev->entries[n-1];
        /* Stage 3 can cull part of the leading view. The third copy can
         * then be the mascot or the world pass with the same 16 values. */
        if(x->depth!=0x08d39000 ||
           (x->tex!=0x0247e100 && (i<2 || (x->tex!=0x0013e900 && x->tex!=0x01112000))) ||
           x->shader!=UINT64_C(0x9a132be93c06f985) ||
           x->shader!=y->shader || x->tex!=y->tex || x->depth!=y->depth ||
           !y->used || memcmp(x->m,a,64) || memcmp(y->m,b,64))return 0;
    }
    return tp_project_prior(a,b,m,key);
}
static int tp_project_prior(const float *a,const float *b,const float *m,float *key){
    /* The upper three rows of a camera projection are orthogonal.
     * Invert the rotation and scale to recover the current world model,
     * then project through the actual previous view, including W. */
    double den[3];
    for(int i=0;i<3;i++){
        const float *row=a+4*i,*old=b+4*i;
        den[i]=(double)row[0]*row[0]+(double)row[1]*row[1]+(double)row[2]*row[2];
        if(!(den[i]>.01 && den[i]<100 &&
             fabs(tp_row_dot(old,old)/den[i]-1.)<.00001))return 0;
        for(int j=0;j<i;j++)
            if(!(fabsf(tp_row_dot(row,a+4*j))<.00002f &&
                 fabsf(tp_row_dot(old,b+4*j))<.00002f))return 0;
    }
    for(int i=0;i<4;i++){
        double row[4]={0.,0.,0.,b[4*i+3]};
        for(int j=0;j<3;j++){
            double w=0.;
            for(int k=0;k<3;k++)w+=(double)b[4*i+k]*a[4*j+k];
            w/=den[j];
            for(int k=0;k<3;k++)row[k]+=w*m[4*j+k];
            row[3]+=w*((double)m[4*j+3]-a[4*j+3]);
        }
        for(int k=0;k<4;k++)key[4*i+k]=(float)row[k];
    }
    return 1;
}
static inline int tp_camera_equal(const float *key,const float *m){
    for(int i=0;i<16;i++)if(!(fabsf(m[i]-key[i])<.00005f))return 0;
    return 1;
}
static tp_observed *tp_view_endpoint(tp_pose_set *prev,const tp_observed *d,
                                      const float *key,int prefer_unused){
    tp_observed *match=NULL;
    /* The ordinary nearest match can consume a neighbouring wall panel
     * before it is drawn. Search the immutable observations here. */
    if(!(fabsf(key[3])<100001.f))return NULL;
    if(!tp_camera_index.ready)tp_camera_prepare(prev);
    /* A qualifying projection lies in one or both endpoint bins. If
     * distinct bins produce matches the projected matrices necessarily
     * differ, and the existing ambiguity check rejects both. */
    int lo=(int)((key[3]-.00005f)*8.f),hi=(int)((key[3]+.00005f)*8.f);
    for(int x=lo;x<=hi;x++)
    for(unsigned n=tp_camera_index.range[(u32)x&1023u];n;n=tp_camera_index.next_range[n-1]){
        tp_observed *p=&prev->entries[n-1];
        if(p->shader!=d->shader || p->tex!=d->tex || p->depth!=d->depth ||
           !tp_camera_equal(key,p->m))continue;
        if(match && memcmp(match->m,p->m,64))return NULL;
        /* Split colour draws can differ by a rounding bit in the model
         * constants. Distinct model or normal data still rejects the pair. */
        if(match && d->depth==0x06a59000)
            for(int i=16;i<48;i++)if(!(fabsf(match->m[i]-p->m[i])<.00001f))return NULL;
        if(!match || (prefer_unused && match->used && !p->used))match=p;
    }
    return match;
}
/* Verify that the corresponding depth geometry already chose exactly
 * these two projections, regardless of draw order and projected distance. */
static int tp_depth_pair(const tp_pose_set *now,const tp_pose_set *prev,const int *links,
                         u32 tex,const float *m,const float *prior){
    u32 h=tp_material_bucket(0x08d39000,tex,UINT64_C(0x9a132be93c06f985));
    for(unsigned n=now->exact[tp_exact_bucket(h,m)];n;n=now->next_exact[n-1]){
        unsigned i=n-1;
        const tp_observed *o=&now->entries[i];
        if(o->depth==0x08d39000 && o->tex==tex && links[i]>0 &&
           o->shader==UINT64_C(0x9a132be93c06f985) && (unsigned)links[i]<=prev->count &&
           !memcmp(o->m,m,64) && !memcmp(prev->entries[links[i]-1].m,prior,64))return 1;
    }
    return 0;
}
static tp_observed *tp_camera_endpoint(tp_pose_set *now,tp_pose_set *prev,
                                        int *links){
    const tp_observed *d=&now->entries[now->count-1];
    if(!((d->depth==0x06a59000 && d->tex==0x044f4d00 && d->shader==UINT64_C(0xc121a02fd0c6817f)) ||
         (d->depth==0x08d39000 && d->tex==0x00fd1e00 && d->shader==UINT64_C(0x9a132be93c06f985))))return NULL;
    float key[16];
    if(!tp_camera_key(now,prev,links,d->m,key))return NULL;
    tp_observed *match=tp_view_endpoint(prev,d,key,1);
    if(!match)return NULL;
    if(d->depth==0x08d39000){
        /* The pooled depth material serves many different parts. Require
         * a unique prior colour material for this exact old projection. */
        int found=0;
        u32 k=tp_exact_bucket(0,match->m);
        for(unsigned n=tp_camera_index.colour[k];n;n=tp_camera_index.next_colour[n-1]){
            const tp_observed *o=&prev->entries[n-1];
            if(o->depth==0x06a59000 && o->shader==UINT64_C(0xc121a02fd0c6817f) &&
               !memcmp(o->m,match->m,64)){
                if(o->tex!=0x044f4d00)return NULL;
                found=1;
            }
        }
        if(!found)return NULL;
    }else if(!tp_depth_pair(now,prev,links,0x00fd1e00,d->m,match->m))return NULL;
    return match;
}
