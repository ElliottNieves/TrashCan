#pragma once
/* Secondary display only. Called after other pose decisions and before
 * packet upload, while the current observed draw is still the last one.
 * A negative depth link alone is insufficient: its camera fallback may
 * already have resolved the display matrix. */
typedef struct {
    u32 stamp,vertices,indices;
    int prior;
} tp_hk_zrecord;
static tp_hk_zrecord tp_hk_zrecords[4096];
/* Any collision merely triggers the full geometry checks. */
static struct {u32 stamp,n;} tp_hk_zpossible[1024];
static const tp_observed *tp_hk_znear(const tp_pose_set *now,const tp_pose_set *prev,unsigned i){
    const tp_observed *d=now->entries+i;
    const int link=tp_pose_links[i];
    if(link<=0 || (unsigned)link>prev->count)return NULL;
    const tp_observed *picked=prev->entries+link-1;
    const tp_world_mesh *mesh=tp_world_meshes[tp_history_index]+i;
    /* Only replace a long jump to demonstrably different local geometry.
     * Reject a changing camera and multiple nearby copies of the same
     * fragment, even if the nominal score prefers one. */
    if(picked->depth!=d->depth || picked->shader!=d->shader || picked->tex!=d->tex ||
       !memcmp(mesh,&tp_world_meshes[1-tp_history_index][link-1],36) ||
       !tp_world_valid(mesh) || memcmp(now->entries[0].m,prev->entries[0].m,64) ||
       !(tp_distance(picked->m,d->m)>.8f) || !tp_world_valid(&tp_world_meshes[1-tp_history_index][link-1]))return NULL;
    const tp_observed *found=NULL;
    /* heads is mutable in the matcher; the immutable observed entries
     * include previous fragments already consumed by a wrong assignment.
     * This rare path also checks for a conflicting geometry witness. */
    for(unsigned j=0;j<prev->count;j++){
        const tp_observed *p=prev->entries+j;
        if(p->depth!=d->depth || p->tex!=d->tex || p->shader!=d->shader ||
           memcmp(mesh,&tp_world_meshes[1-tp_history_index][j],36))continue;
        float cost=tp_distance(p->m,d->m);
        if(!(cost<.125f))continue;
        if(found || cost>=.025f || !tp_prior_coloured(prev,d->tex,UINT64_C(0x78437a03618a2949),p->m) ||
           tp_prior_coloured(prev,d->tex,UINT64_C(0xc121a02fd0c6817f),p->m))return NULL;
        found=p;
    }
    return found;
}
/* When the view turns, the nominal depth endpoint can already belong
 * to a different object. Two distinct held submeshes have to account for
 * the old pose, both with exact local coordinates and a round-trip
 * projection. Never reject a link on a similarity or distance alone. */
static int tp_hk_zoccupied(const tp_pose_set *now,const tp_pose_set *prev,unsigned i){
    const int link=tp_pose_links[i];
    if(link<=0 || (unsigned)link>prev->count || tp_pose_links[0]<=0)return 0;
    const tp_observed *d=now->entries+i,*p=prev->entries+link-1;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    const tp_world_mesh *x=tp_world_meshes[tp_history_index],*y=tp_world_meshes[1-tp_history_index];
    if(p->tex!=d->tex || p->depth!=d->depth || p->shader!=d->shader ||
       !memcmp(x+i,y+link-1,36) || !tp_world_valid(x+i) ||
       !(tp_distance(p->m,d->m)>1.f) || !tp_view_anchors(now,prev,tp_pose_links))return 0;
    float projected[16],back[16];
    if(!(tp_distance(a,b)<12.25f) || !tp_project_prior(b,a,p->m,projected) ||
       tp_distance(projected,d->m)<.125f ||
       !tp_prior_coloured(prev,d->tex,UINT64_C(0xc121a02fd0c6817f),p->m))return 0;
    u32 bucket=tp_exact_bucket(tp_material_bucket(d->depth,d->tex,d->shader),p->m);
    const tp_observed *first=NULL;
    unsigned first_i=0;
    for(unsigned j=2;j<i;j++){
        const tp_observed *s=now->entries+j;
        const tp_hk_zrecord *r=tp_hk_zrecords+j;
        if(s->tex!=d->tex || s->depth!=d->depth || s->shader!=d->shader ||
           r->stamp!=tp_history_frame || r->prior || !tp_camera_equal(projected,s->m) ||
           !tp_project_prior(a,b,s->m,back) || !tp_camera_equal(back,p->m) ||
           !tp_world_valid(x+j) || !memcmp(x+i,x+j,36))continue;
        for(unsigned n=prev->exact[bucket];n;n=prev->next_exact[n-1]){
            const tp_observed *old=prev->entries+n-1;
            if(old->tex!=p->tex || old->depth!=p->depth || old->shader!=p->shader ||
               memcmp(old->m,p->m,64) || memcmp(x+j,y+n-1,36))continue;
            if(first && !memcmp(first->m,s->m,64) && memcmp(x+first_i,x+j,36))return 1;
            first=s;first_i=j;
        }
    }
    return 0;
}
static int tp_hk_zsync(u32 depth,u32 tex,u64 shader,const float *m,int moved,float *out,
                       u32 vertices,u32 indices,u32 stride,const void *xyz){
    if(tp_hk_flicker_mode!=1 || tp_identity || !tp_world_match || !tp_score_motion ||
       tp_pan.state>0 || !xyz || vertices<3 || indices<3 || !tex)return 0;
    const u64 dv=UINT64_C(0x9a132be93c06f985),cv=UINT64_C(0xc121a02fd0c6817f),
              fv=UINT64_C(0x78437a03618a2949);
    const int z=depth==0x08d39000 && shader==dv && stride==32;
    const int c=depth==0x06a59000 && (shader==cv || shader==fv) && stride==48;
    if(!z && !c)return 0;
    const tp_pose_set *now=tp_history+tp_history_index,*prev=tp_history+(1-tp_history_index);
    if(now->count<3 || now->count>=4096 || prev->count<2 || prev->count>=4096 ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900)return 0;
    const unsigned i=now->count-1;
    const tp_observed *d=&now->entries[i];
    if(d->depth!=depth || d->tex!=tex || d->shader!=shader || memcmp(d->m,m,64) ||
       !memcmp(m,now->entries[0].m,64))return 0;
    const tp_world_mesh *geometry=tp_world_meshes[tp_history_index];
    if(z){
        if(memcmp(xyz,&geometry[i],12))return 0;
        u32 bucket=tp_material_bucket(depth,tex,shader);
        if(!moved && (tp_pose_links[i]==-2 || tp_pose_links[i]==-3 || tp_pose_links[i]==-4)){
            if(tp_hk_zpossible[bucket].stamp!=tp_history_frame){
                tp_hk_zpossible[bucket].stamp=tp_history_frame;
                tp_hk_zpossible[bucket].n=0;
            }
            ++tp_hk_zpossible[bucket].n;
            tp_hk_zrecords[i]=(tp_hk_zrecord){tp_history_frame,vertices,indices,0};
            return 0;
        }
        if(!moved || !memcmp(out,m,64))return 0;
        if(tp_hk_zpossible[bucket].stamp==tp_history_frame && tp_hk_zpossible[bucket].n>=2 &&
           memcmp(now->entries[0].m,prev->entries[0].m,64) && tp_hk_zoccupied(now,prev,i)){
            tp_hk_zrecords[i]=(tp_hk_zrecord){tp_history_frame,vertices,indices,0};
            memcpy(out,m,192);
            return 1;
        }
        const tp_observed *match=tp_hk_znear(now,prev,i);
        float mid[16];
        if(!match || !tp_half_pose(mid,match->m,m) || !memcmp(out,mid,64))return 0;
        tp_hk_zrecords[i]=(tp_hk_zrecord){tp_history_frame,vertices,indices,
                             (int)(match-prev->entries)+1};
        memcpy(out,m,192);memcpy(out,mid,64);
        return 1;
    }
    if(!moved || tp_pose_links[i]<=0 || !memcmp(out,m,64))return 0;
    /* A clipped pass can have multiple subdraws with identical transforms.
     * Require all depth witnesses to agree, including the exact matching
     * geometry, with no conflict, before holding a colour draw. */
    u32 b=tp_exact_bucket(tp_material_bucket(0x08d39000,tex,dv),m);
    int prior=-1;
    unsigned hits=0;
    for(unsigned n=now->exact[b];n;n=now->next_exact[n-1]){
        const tp_observed *p=&now->entries[n-1];
        if(p->tex!=tex || p->depth!=0x08d39000 || p->shader!=dv || memcmp(p->m,m,64))continue;
        const tp_hk_zrecord *r=&tp_hk_zrecords[n-1];
        if(r->stamp!=tp_history_frame || (prior>=0 && prior!=r->prior))return 0;
        prior=r->prior;
        if(r->vertices==vertices && r->indices==indices &&
           !memcmp(&geometry[n-1],xyz,12) && tp_world_valid(&geometry[n-1]))++hits;
    }
    if(hits!=1 || prior!=0)return 0;
    memcpy(out,m,192);
    return 1;
}
