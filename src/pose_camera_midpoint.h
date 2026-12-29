#pragma once
/* A rotating camera has one midpoint view. Averaging the projected
 * translation of each static model independently draws its origin along
 * a chord, while its basis follows the camera's arc. The resulting offset
 * depends on where that particular mesh was authored in the scene. */
static int tp_shared_camera,tp_static_fragment;
static struct {
    int ready;
    double offset[4][3];
    uint16_t depth[2048],next[4096];
    unsigned char fragment[4096];
} tp_camera_mid;

static int tp_camera_prepare_mid(const tp_pose_set *now,const tp_pose_set *prev){
    if(tp_world_actor[1-tp_history_index]!=0x0013e900 ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900 ||
       now->count<3 || prev->count<2)return 0;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    for(int i=0;i<2;i++){
        const tp_observed *d=&now->entries[i];
        int link=tp_pose_links[i];
        if(link<=0 || (unsigned)link>prev->count ||
           d->depth!=0x08d39000 || d->tex!=0x0247e100 ||
           d->shader!=UINT64_C(0x9a132be93c06f985) || memcmp(d->m,a,64))return 0;
        const tp_observed *p=&prev->entries[link-1];
        if(p->depth!=d->depth || p->shader!=d->shader || p->tex!=d->tex ||
           memcmp(p->m,b,64))return 0;
    }
    float half[16];
    if(!(tp_distance(b,a)<12.25f) || !tp_half_pose(half,b,a))return 0;
    /* Composition with the relative rotation already gives a static
     * model the right basis. Only correct the translation, including W.
     * Compute (half.R - (a.R + b.R)/2) * inverse(a.R) once per view. */
    double largest=0.;
    for(int i=0;i<4;i++)for(int j=0;j<3;j++){
        double sum=0.,den=0.;
        for(int k=0;k<3;k++){
            const double scale=a[j*4+k];
            const double delta=half[i*4+k]-.5*((double)a[i*4+k]+b[i*4+k]);
            sum+=delta*scale;
            den+=scale*scale;
        }
        if(!(den>.01 && den<100.))return 0;
        tp_camera_mid.offset[i][j]=sum/den;
        if(fabs(sum/den)>largest)largest=fabs(sum/den);
    }
    if(!(largest>.00001 && largest<.12))return 0;
    memset(tp_camera_mid.depth,0,sizeof(tp_camera_mid.depth));
    if(tp_static_fragment)memset(tp_camera_mid.fragment,0,sizeof(tp_camera_mid.fragment));
    return 1;
}

/* A Stage 3 fragment resting on the pavement can appear to move several
 * units just because the camera turns. Only treat it as part of that
 * stationary scene after proving the camera motion, both views, the old
 * colour and depth materials, and the same non-collinear depth vertices. */
static tp_observed *tp_camera_fragment(const tp_pose_set *now,tp_pose_set *prev,int link){
    const u64 dv=UINT64_C(0x9a132be93c06f985),cv=UINT64_C(0x78437a03618a2949);
    const tp_observed *d=&now->entries[now->count-1];
    if(tp_camera_mid.ready!=1 || (link!=-2 && link!=-3) || d->tex!=0x0200b500 ||
       !((d->depth==0x06a59000 && d->shader==cv) ||
         (d->depth==0x08d39000 && d->shader==dv)))return NULL;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    float camera=tp_distance(b,a),key[16];
    if(!(camera>1.f && camera<12.25f) || !tp_project_prior(a,b,d->m,key))return NULL;
    tp_observed *p=tp_view_endpoint(prev,d,key,0);
    if(!p || p->used || tp_world_claim[p-prev->entries] || tp_camera_mid.fragment[p-prev->entries] ||
       !(tp_distance(key,p->m)<1.e-8f) || !tp_project_prior(b,a,p->m,key) ||
       !tp_camera_equal(key,d->m) || !(tp_distance(key,d->m)<1.e-8f))return NULL;
    /* Do not override the normal matcher on a short or unbounded step. */
    float apparent=tp_distance(p->m,d->m);
    if(!(apparent>=12.25f && apparent<20.25f))return NULL;
    int colour=-1,depth=-1;
    for(unsigned i=0;i<prev->count;i++){
        const tp_observed *o=prev->entries+i;
        if(o->tex!=d->tex || memcmp(o->m,p->m,64))continue;
        if(o->depth==0x06a59000){
            if(colour>=0 || o->shader!=cv)return NULL;
            colour=(int)i;
        }else if(o->depth==0x08d39000){
            if(depth>=0 || o->shader!=dv)return NULL;
            depth=(int)i;
        }
    }
    if(colour<0 || depth<0)return NULL;
    const tp_world_mesh *old=&tp_world_meshes[1-tp_history_index][depth];
    if(!tp_world_valid(old))return NULL;
    if(d->depth==0x08d39000){
        if(memcmp(old,&tp_world_meshes[tp_history_index][now->count-1],sizeof(*old)))return NULL;
    }else{
        /* This exact depth pair must already have passed the common
         * camera check on this draw list, independently of colour. */
        unsigned n=tp_camera_mid.depth[tp_exact_bucket(0,d->m)];
        for(;n;n=tp_camera_mid.next[n-1])
            if(tp_pose_links[n-1]==depth+1 && !memcmp(now->entries[n-1].m,d->m,64) &&
               !memcmp(old,&tp_world_meshes[tp_history_index][n-1],sizeof(*old)))break;
        if(!n)return NULL;
    }
    return p;
}

static void tp_camera_correct_mid(const tp_pose_set *now,const tp_pose_set *prev,float *out){
    if(now->count<3)return;
    if(!tp_camera_mid.ready)
        tp_camera_mid.ready=tp_camera_prepare_mid(now,prev)?1:-1;
    if(tp_camera_mid.ready<0)return;
    const tp_observed *d=&now->entries[now->count-1];
    const int link=tp_pose_links[now->count-1];
    /* Include all matching colours, even the separate 7ae4a43afca7f832
     * pass. Leave light projections and ambiguous atlas draws alone. */
    if(link<=0 || (unsigned)link>prev->count ||
       (d->depth!=0x06a59000 && d->depth!=0x08d39000))return;
    const tp_observed *p=&prev->entries[link-1];
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(!memcmp(d->m,a,64) || p->tex!=d->tex || p->depth!=d->depth || p->shader!=d->shader)return;
    u32 bucket=tp_exact_bucket(0,d->m);
    if(d->depth==0x08d39000){
        /* Require the full prior and current projections, including W,
         * to match a stationary model in this camera. */
        float key[16];
        if(!tp_project_prior(a,b,d->m,key) || !tp_camera_equal(key,p->m) ||
           !tp_project_prior(b,a,p->m,key) || !tp_camera_equal(key,d->m))return;
        tp_camera_mid.next[now->count-1]=tp_camera_mid.depth[bucket];
        tp_camera_mid.depth[bucket]=(uint16_t)now->count;
    }else{
        /* A pooled depth material need not have the same texture as the
         * colour. Require a corrected depth draw with the same two poses.
         * This reuses its stationary-model proof without a second inverse. */
        unsigned n=tp_camera_mid.depth[bucket];
        for(;n;n=tp_camera_mid.next[n-1]){
            int old=tp_pose_links[n-1];
            if(!memcmp(now->entries[n-1].m,d->m,64) &&
               !memcmp(prev->entries[old-1].m,p->m,64))break;
        }
        if(!n)return;
    }
    for(int i=0;i<4;i++){
        double offset=0.;
        for(int j=0;j<3;j++)
            offset+=tp_camera_mid.offset[i][j]*((double)d->m[4*j+3]-a[4*j+3]);
        out[4*i+3]=(float)(out[4*i+3]+offset);
    }
    if(tp_pose_log && d->depth==0x06a59000){
        static unsigned pairs;
        unsigned count=++pairs;
        if(!(count&(count-1)))
            fprintf(stderr,"[tp-shared-camera] frame=%u tex=%08x pairs=%u\n",
                    tp_history_frame,d->tex,count);
    }
}
