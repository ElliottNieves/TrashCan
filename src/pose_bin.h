#pragma once
/* On the Stage 3 camera turn the bin can change from two batches to
 * three. The depth stream is consecutive and tp_split_endpoint can reuse
 * its third view. The base colour comes hundreds of draws later. Require
 * the same actual base triangle in both passes on both real frames, and
 * verify the two already-paired colour draws before reusing their view. */
static tp_observed *tp_bin_endpoint(const tp_pose_set *now,tp_pose_set *prev){
    if(now->count<6 || prev->count<4 || tp_legacy_split)return NULL;
    const unsigned last=now->count-1;
    const tp_observed *d=&now->entries[last];
    if(d->tex!=0x0247e100 || d->depth!=0x06a59000 ||
       d->shader!=UINT64_C(0xc121a02fd0c6817f) ||
       tp_pose_links[last]!=-2 || tp_world_stage(now)!=0x0013e900 ||
       tp_world_stage(prev)!=0x0013e900)return NULL;
    const tp_observed *a=now->entries,*b=prev->entries;
    const int left=tp_pose_links[0],right=tp_pose_links[1];
    if(!((left==1 && right==2) || (left==2 && right==1)) || tp_pose_links[2]!=right ||
       !tp_same_endpoint(a,a+1) || !tp_same_endpoint(a,a+2) || !tp_same_endpoint(b,b+1) ||
       memcmp(d->m,a->m,64) || !memcmp(a->m,b->m,64) || !(tp_distance(b->m,a->m)<12.25f))
        return NULL;
    const tp_world_mesh *cur=tp_world_meshes[tp_history_index];
    const tp_world_mesh *old=tp_world_meshes[1-tp_history_index];
    const tp_world_mesh *base=cur+last;
    if(!tp_world_valid(base) || memcmp(base,cur+2,sizeof(*base)) ||
       memcmp(base,old+1,sizeof(*base)) || !memcmp(base,old,sizeof(*base)) ||
       !memcmp(base,cur,sizeof(*base)) || !memcmp(base,cur+1,sizeof(*base)))return NULL;
    const u32 k=tp_exact_bucket(tp_material_bucket(d->depth,d->tex,d->shader),d->m);
    tp_observed *mates[2];
    unsigned count=0;
    for(u32 j=now->exact[k];j;j=now->next_exact[j-1]){
        const tp_observed *entry=now->entries+j-1;
        if(entry==d || entry->depth!=d->depth || entry->tex!=d->tex || entry->shader!=d->shader)
            continue;
        const int link=tp_pose_links[j-1];
        if(!tp_same_endpoint(d,entry) || count>=2 || link<=0 || (unsigned)link>prev->count)
            return NULL;
        mates[count++]=&prev->entries[link-1];
    }
    if(count!=2 || mates[0]==mates[1] || !tp_same_endpoint(mates[0],mates[1]) ||
       mates[0]->tex!=d->tex || mates[0]->depth!=d->depth || mates[0]->shader!=d->shader ||
       memcmp(mates[0]->m,b->m,64))return NULL;
    int x=!memcmp(base,old+(mates[0]-b),sizeof(*base));
    int y=!memcmp(base,old+(mates[1]-b),sizeof(*base));
    if(x==y)return NULL;
    return x ? mates[0] : mates[1];
}
