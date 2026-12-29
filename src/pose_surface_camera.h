#pragma once
/* The first two depth draws also identify the view used by Stage 3
 * scenery rendered without a depth attachment. Both links must point to
 * the same old camera. Do not claim or consume either depth draw again. */
static int tp_view_anchors(const tp_pose_set *now,const tp_pose_set *prev,const int *links){
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    for(int i=0;i<2;i++){
        const tp_observed *p=&now->entries[i];
        if(links[i]<=0 || (unsigned)links[i]>prev->count ||
           p->depth!=0x08d39000 || p->tex!=now->entries[0].tex ||
           p->shader!=UINT64_C(0x9a132be93c06f985) || memcmp(p->m,a,64))return 0;
        /* The common camera matcher may reuse one proven depth endpoint
         * for both draws on a fast turn. Independently verify both old
         * leading depth draws as well as the endpoint each link selected. */
        const tp_observed *anchor=&prev->entries[i];
        if(anchor->depth!=p->depth || anchor->tex!=p->tex || anchor->shader!=p->shader ||
           memcmp(anchor->m,b,64))return 0;
        const tp_observed *old=&prev->entries[links[i]-1];
        if(old->depth!=p->depth || old->tex!=p->tex || old->shader!=p->shader ||
           memcmp(old->m,b,64))return 0;
    }
    return 1;
}
/* WaterSurface and WaterFront share the stage's world-to-clip transform.
 * Their unused texture binding alternates between two render targets, so
 * the ordinary same-material pose lookup misses both draws on camera pans.
 * Require two original depth matches and both prior draws per layer in
 * that same view. The caller separately proves the visible grid pair. */
static int tp_surface_camera_pose(const tp_pose_set *now,const tp_pose_set *prev,
                                  const int *links,const float *m,float *out,int oil){
    if(now->count<3 || now->count>=4096 || prev->count<4 || prev->count>=4096)return 0;
    const u32 stage=tp_world_stage(now);
    /* Stage 4 shares this program between water and oil. Require both
     * real grids in the old view, and the oil renderer as well, so that
     * a water-only option cannot pull the two layers apart. */
    const unsigned layers=stage==0x0013e900 ? 1 : stage==0x0000c800 && oil ? 2 : 0;
    if(!layers || tp_world_stage(prev)!=stage)return 0;
    const tp_observed *d=&now->entries[now->count-1];
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(links[now->count-1]!=-2 || d->shader!=UINT64_C(0x3fdd69382e810c2d) ||
       d->depth!=0x06a59000 || (d->tex!=0x07839000 && d->tex!=0x07b39000) ||
       memcmp(m,d->m,sizeof(d->m)) || memcmp(a,m,64) || !memcmp(a,b,64))return 0;
    if(!tp_view_anchors(now,prev,links))return 0;
    const u32 tex=d->tex==0x07839000 ? 0x07b39000 : 0x07839000;
    const u32 h=tp_material_bucket(d->depth,tex,d->shader);
    unsigned found=0;
    for(unsigned i=prev->exact[tp_exact_bucket(h,b)];i;i=prev->next_exact[i-1]){
        const tp_observed *old=&prev->entries[i-1];
        if(old->depth==d->depth && old->shader==d->shader && old->tex==tex &&
           !memcmp(old->m,b,64))++found;
    }
    float half[16];
    if(found!=2*layers || !(tp_distance(b,a)<12.25f) || !tp_half_pose(half,b,a))return 0;
    memcpy(out,half,sizeof(half));
    memcpy(out+16,m+16,32*sizeof(float));
    return 1;
}

/* Each level has its own allocation for the same three HOLD lights.
 * The wire mesh is specific to Stage 3. Require the fixed stage and
 * texture pair before asking for an expensive pipeline key. */
static inline u32 tp_scenery_first(u32 stage,u32 tex){
    switch(tex){
    case 0x0451a900:return stage==0x0013e900 ? 0x01268100 : 0;
    case 0x01a5ad00:return stage==0x0037c900 ? 0x0062b500 : 0;
    case 0x01980200:return stage==0x0034c900 ? 0x00646e00 : 0;
    case 0x03b77500:return stage==0x0013e900 ? 0x006d5700 : 0;
    case 0x01dedb00:return stage==0x0000c800 ? 0x00655480 : 0;
    case 0x01e82b00:return stage==0x00289f00 ? 0x00607d00 : 0;
    default:return 0;
    }
}
/* Animated billboards reuse the lamp texture. Require the exact
 * source range, step and geometry of the fixed meshes. */
static int tp_scenery_source(u32 first,u64 key,u32 indices,u32 count,u32 stride,u32 base,u32 pos){
    if(!first || base || stride!=48)return 0;
    if(first==0x01268100 && key==UINT64_C(0x439cb5f51835f8c9) && indices==90 && count==32)
        return pos>=0x01268100 && pos<=0x0126e300 && (pos-0x01268100)%0x700==0;
    if(first!=0x01268100 && key==UINT64_C(0x3e46d2095eb98adf) && indices==6 && count==4)
        return pos==first || pos==first+0x300 || pos==first+0x600;
    return 0;
}
static int tp_scenery_camera_pose(const tp_pose_set *now,const tp_pose_set *prev,
                                   const int *links,const float *m,float *out){
    if(now->count<2 || prev->count<2 || now->count>=4096 || prev->count>=4096 ||
       !tp_world_stage(now) || tp_world_stage(prev)!=tp_world_stage(now))return 0;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    float half[16];
    if(memcmp(m,a,64) || !memcmp(a,b,64) || !tp_view_anchors(now,prev,links) ||
       !(tp_distance(b,a)<12.25f) || !tp_half_pose(half,b,a))return 0;
    memcpy(out,half,sizeof(half));
    memcpy(out+16,m+16,32*sizeof(float));
    return 1;
}
