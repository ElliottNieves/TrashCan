#pragma once
/* Stage 3 coffin: both lid and box have slightly different projections
 * during a drop. Culling can replace the whole first triangle, but each
 * intact part stays on its own side of the local joining plane. */
static int tp_coffin_role(const tp_world_mesh *mesh){
    if(!tp_world_valid(mesh))return 0;
    unsigned planes=0;
    for(int i=0;i<3;i++){
        const float *p=mesh->xyz[i];
        if(fabsf(p[0])>.49f || fabsf(p[1])>1.12f)return 0;
        if(fabsf(p[2]-.0431f)<.0001f)continue;
        if(fabsf(p[2]-.11f)<.0001f)planes|=1;
        else if(fabsf(p[2]+.2749f)<.0001f)planes|=2;
        else return 0;
    }
    return planes==3?0:(int)planes;
}
static int tp_coffin_motion;
static tp_observed *tp_coffin_endpoint(const tp_pose_set *now,tp_pose_set *prev,
                                         u32 h,const float den[3],float best){
    const tp_observed *d=&now->entries[now->count-1];
    if(!tp_coffin_motion || d->tex!=0x00aff500 || !tp_deform_skin ||
       (d->depth!=0x06a59000 && d->depth!=0x08d39000) ||
       !tp_world_pass(d->depth,d->shader) || tp_world_stage(now)!=0x0013e900 ||
       tp_world_stage(prev)!=0x0013e900)return NULL;
    tp_world_mesh *cur=tp_world_meshes[tp_history_index],*old=tp_world_meshes[1-tp_history_index];
    int role=tp_coffin_role(cur+now->count-1);
    if(!role)return NULL;
    /* Exactly one complete box. A fragment using this atlas has a
     * different colour program and must never be the motion source. */
    int source[3]={-1,-1,-1};
    for(unsigned i=0;i<prev->count;i++){
        const tp_observed *p=&prev->entries[i];
        if(p->tex!=d->tex || p->depth!=0x06a59000 ||
           p->shader!=UINT64_C(0xc121a02fd0c6817f))continue;
        int a=tp_coffin_role(old+i);
        if(!a || source[a]>=0)return NULL;
        source[a]=(int)i;
    }
    if(source[1]<0 || source[2]<0)return NULL;
    const float *a=prev->entries[source[1]].m,*b=prev->entries[source[2]].m;
    if(!(tp_distance(a,b)<.001f))return NULL;
    const float *m=prev->entries[source[role]].m;
    float dist=tp_scaled_distance(m,d->m,den);
    if(!(dist<=best*1.5f+.0001f && dist<1.44f))return NULL;
    /* A fast fall is nearly vertical. Preserve the hold on a jump
     * between NEXT and release, even with matching local geometry. */
    if(dist>.25f && (!(m[7]-d->m[7]>1.f) || fabsf(m[3]-d->m[3])>.45f ||
                    fabsf(m[11]-d->m[11])>.15f))return NULL;
    tp_observed *hit=NULL;
    for(int n=prev->heads[h];n;n=prev->entries[n-1].link){
        tp_observed *p=&prev->entries[n-1];
        if(p->shader!=d->shader || p->tex!=d->tex || p->depth!=d->depth ||
           memcmp(p->m,m,64) || memcmp(old+n-1,old+source[role],sizeof(*old)))continue;
        if(hit || tp_world_claim[n-1])return NULL;
        hit=p;
    }
    if(hit && d->depth==0x06a59000 && !tp_depth_pair(now,prev,tp_pose_links,d->tex,d->m,m))return NULL;
    return hit;
}
