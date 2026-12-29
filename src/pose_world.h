#pragma once
/* A controllable object can be made up of several parts. They can have
 * nearly identical origins and share the same material, even when their
 * local geometry is different. The guest's streaming buffer offset and
 * post-culling vertex count are not stable identifiers. */
typedef struct {float xyz[3][3];} tp_world_mesh;
static tp_world_mesh tp_world_meshes[2][4096];
static unsigned char tp_world_claim[4096];
static int tp_world_match,tp_world_trace;
static int tp_legacy_sweep;
static unsigned tp_world_matches,tp_sweep_matches;
static u32 tp_world_actor[2];
static inline u32 tp_world_stage(const tp_pose_set *set){
    const tp_observed *p=set->entries;
    if(!set->count || p->depth!=0x08d39000 ||
       p->shader!=UINT64_C(0x9a132be93c06f985))return 0;
    switch(p->tex){
    case 0x0b4ce000:return 0x0037c900;
    case 0x0b114000:return 0x0034c900;
    case 0x0247e100:return 0x0013e900;
    case 0x0a6c4000:return 0x0000c800;
    case 0x0a46c000:return 0x00289f00;
    default:return 0;
    }
}
static inline int tp_world_pass(u32 z,u64 shader){
    if(z==0x06a59000)return shader==UINT64_C(0xc121a02fd0c6817f);
    return (z==0x08d39000 || z==0x07439000 || z==0x07339000) &&
        shader==UINT64_C(0x9a132be93c06f985);
}
static inline tp_world_mesh tp_world_vertices(const u8 *vb,u32 count,u32 stride){
    tp_world_mesh mesh={0};
    if(vb && count>=3 && stride>=12)
        for(int i=0;i<3;i++)memcpy(mesh.xyz[i],vb+i*stride,12);
    return mesh;
}
static int tp_world_valid(const tp_world_mesh *m){
    float a[3],b[3];
    for(int i=0;i<3;i++){
        for(int j=0;j<3;j++)if(!(fabsf(m->xyz[i][j])<10000.f))return 0;
        a[i]=m->xyz[1][i]-m->xyz[0][i];
        b[i]=m->xyz[2][i]-m->xyz[0][i];
    }
    float x=a[1]*b[2]-a[2]*b[1],y=a[2]*b[0]-a[0]*b[2],z=a[0]*b[1]-a[1]*b[0];
    return x*x+y*y+z*z>1.e-15f;
}
/* Shattered pieces use a different colour program. Its local positions
 * are not in the rigid colour stream. Require a unique vertex match on the
 * depth pass and a fragment draw with the same exact projection at each
 * endpoint. A newly split object cannot inherit its unbroken colour. */
static tp_observed *tp_fragment_endpoint(const tp_pose_set *now,tp_pose_set *prev,
                                         u32 h,const float den[3],float best){
    const tp_observed *d=&now->entries[now->count-1];
    const u64 program=UINT64_C(0x9a132be93c06f985);
    u32 k=tp_exact_bucket(tp_material_bucket(0x08d39000,d->tex,program),d->m);
    tp_observed *answer=NULL;
    for(unsigned n=now->exact[k];n;n=now->next_exact[n-1]){
        const tp_observed *z=&now->entries[n-1];
        int old=tp_pose_links[n-1];
        if(z->depth!=0x08d39000 || z->tex!=d->tex || z->shader!=program ||
           old<=0 || (unsigned)old>prev->count || memcmp(z->m,d->m,64))continue;
        const tp_world_mesh *a=&tp_world_meshes[tp_history_index][n-1];
        const tp_world_mesh *b=&tp_world_meshes[1-tp_history_index][old-1];
        if(!tp_world_valid(a) || memcmp(a,b,sizeof(*a)))continue;
        const float *prior=prev->entries[old-1].m;
        for(int j=prev->heads[h];j;j=prev->entries[j-1].link){
            tp_observed *p=&prev->entries[j-1];
            if(p->tex!=d->tex || p->shader!=d->shader || p->depth!=d->depth ||
               memcmp(p->m,prior,64))continue;
            if(answer && memcmp(answer->m,p->m,64))return NULL;
            if(!tp_world_claim[j-1] && !answer)answer=p;
        }
    }
    if(!answer)return NULL;
    float dist=tp_scaled_distance(answer->m,d->m,den);
    return dist<=best*1.5f+.0001f && dist<=.25f ? answer:NULL;
}
static int tp_prior_coloured(const tp_pose_set *prev,u32 tex,u64 shader,const float *m){
    u32 h=tp_material_bucket(0x06a59000,tex,shader);
    for(unsigned n=prev->exact[tp_exact_bucket(h,m)];n;n=prev->next_exact[n-1]){
        const tp_observed *p=&prev->entries[n-1];
        if(p->depth==0x06a59000 && p->shader==shader && p->tex==tex && !memcmp(p->m,m,64))
            return 1;
    }
    return 0;
}
/* A Stage 3 drop can share a texture with shards already in the bin.
 * Limit this exception to the unique intact colour draw whose exact
 * projection and local vertices both corroborate the old endpoint. */
static int tp_intact_pair(const tp_observed *d,const tp_pose_set *prev,const float *old,
                          const tp_world_mesh *mesh){
    if(!tp_deform_skin || d->tex!=0x00aff500 || tp_world_stage(prev)!=0x0013e900 ||
       (d->depth!=0x06a59000 && d->depth!=0x08d39000))return 0;
    int found=0;
    for(unsigned i=0;i<prev->count;i++){
        const tp_observed *q=&prev->entries[i];
        if(q->depth!=0x06a59000 || q->tex!=d->tex || memcmp(q->m,old,64))continue;
        if(q->shader!=UINT64_C(0xc121a02fd0c6817f) ||
           memcmp(&tp_world_meshes[1-tp_history_index][i],mesh,sizeof(*mesh)))return 0;
        found++;
    }
    return found==1;
}
#include "pose_coffin.h"
static tp_observed *tp_world_endpoint(const tp_pose_set *now,tp_pose_set *prev,
                                      u32 h,const float den[3],float best){
    u32 actor=tp_world_actor[1-tp_history_index];
    if(!actor || actor!=tp_world_stage(now) || actor!=tp_world_stage(prev))return NULL;
    const tp_observed *d=&now->entries[now->count-1];
    if(d->depth==0x06a59000 && d->shader==UINT64_C(0x78437a03618a2949))
        return tp_fragment_endpoint(now,prev,h,den,best);
    if(!tp_world_pass(d->depth,d->shader))return NULL;
    const tp_world_mesh *mesh=&tp_world_meshes[tp_history_index][now->count-1];
    if(!tp_world_valid(mesh))return NULL;
    tp_observed *match=NULL;
    for(int n=prev->heads[h];n;n=prev->entries[n-1].link){
        tp_observed *p=&prev->entries[n-1];
        if(p->shader!=d->shader || p->tex!=d->tex || p->depth!=d->depth ||
           memcmp(mesh,&tp_world_meshes[1-tp_history_index][n-1],sizeof(*mesh)))continue;
        /* Copies of the same conveyor mesh are separated by much more
         * than a tick of local travel. For short movements only, exclude
         * distant copies beyond twice the nearest movement and a margin.
         * Keep the full duplicate check for faster motion or camera cuts. */
        if(best<=.16f && tp_scaled_distance(p->m,d->m,den)>best*4.f+.0625f)continue;
        if(match && memcmp(match->m,p->m,64))return NULL;
        if(!match)match=p;
    }
    if(!match)return tp_coffin_endpoint(now,prev,h,den,best);
    if(tp_world_claim[match-prev->entries])return NULL;
    /* Only resolve an actual near tie. Never bypass a camera cut or
     * use a distant copy of a repeated prop as the previous endpoint. */
    float dist=tp_scaled_distance(match->m,d->m,den);
    if(!(dist<=best*1.5f+.0001f && dist<=9.8f))return NULL;
    /* A falling object can break up and switch to the fragment program.
     * Do not carry a fast-moving part through that material transition.
     * Also exclude pooled depth passes without matching prior colour. */
    if(dist>.25f){
        for(unsigned i=0;i<prev->count;i++){
            const tp_observed *p=&prev->entries[i];
            if(p->tex==d->tex && p->depth==0x06a59000 &&
               p->shader!=UINT64_C(0xc121a02fd0c6817f)){
                if(!tp_intact_pair(d,prev,match->m,mesh))return NULL;
                break;
            }
        }
    }
    if(d->depth==0x08d39000 &&
       !tp_prior_coloured(prev,d->tex,UINT64_C(0xc121a02fd0c6817f),match->m) &&
       !tp_prior_coloured(prev,d->tex,UINT64_C(0x78437a03618a2949),match->m))return NULL;
    if(d->depth==0x06a59000 &&
       !tp_depth_pair(now,prev,tp_pose_links,d->tex,d->m,match->m))return NULL;
    return match;
}

/* During the Stage 3 penalty camera's return, even an isolated static
 * object can cross the old near-tie margin (0.8 times the distance cap).
 * Find the actual previous draw by its entire reprojected view instead.
 * Keep the 3.5-unit cut, rotation tests and ordinary consumption order. */
static tp_observed *tp_sweep_candidate(const tp_pose_set *now,tp_pose_set *prev,int link){
    const tp_observed *d=&now->entries[now->count-1];
    if(tp_world_actor[1-tp_history_index]!=0x0013e900 ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900 ||
       prev->count<3 || !tp_sweep_pass(d->depth,d->shader))return NULL;
    /* Newly split geometry has no substantiated old depth endpoint.
     * The changeable atlas 00fa5000 has no unique owner. */
    if(d->depth==0x08d39000 && (link==-2 || d->tex==0x00fa5000))return NULL;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(!memcmp(a,b,64))return NULL;
    float motion=tp_distance(b,a);
    if(!(motion>.01f && motion<12.25f))return NULL;
    int anchor=!memcmp(d->m,a,64);
    int pedestrian=d->shader==UINT64_C(0x44e0e3086ab0948f);
    if(pedestrian && (!tp_deform_skin || !anchor || !tp_walk_part(d->tex)))return NULL;
    if(anchor && motion<=9.8f)return NULL;
    for(unsigned j=0;j<2;j++){
        const tp_observed *p=&prev->entries[j],*q=&now->entries[j];
        if(p->tex!=0x0247e100 || p->depth!=0x08d39000 ||
           p->shader!=UINT64_C(0x9a132be93c06f985) || memcmp(p->m,b,64))return NULL;
        if(j<now->count && (q->tex!=p->tex || q->depth!=p->depth ||
           q->shader!=p->shader || memcmp(q->m,a,64)))return NULL;
    }
    float key[16];
    if(!tp_project_prior(a,b,d->m,key))return NULL;
    if(link>0 && tp_camera_equal(key,prev->entries[link-1].m))return NULL;
    tp_observed *match=tp_view_endpoint(prev,d,key,0);
    if(!match || !(tp_distance(match->m,d->m)<12.25f))return NULL;
    /* Walking motion is already in the vertices. Apply the identical
     * camera to their colour and depth draws during a fast return. */
    if(pedestrian)return tp_depth_pair(now,prev,tp_pose_links,d->tex,d->m,match->m)?match:NULL;
    if(d->depth==0x06a59000 &&
       !tp_depth_pair(now,prev,tp_pose_links,d->tex,d->m,match->m) &&
       !tp_depth_pair(now,prev,tp_pose_links,0x00fd1e00,d->m,match->m) &&
       !(anchor && tp_depth_pair(now,prev,tp_pose_links,0x0247e100,d->m,match->m)))return NULL;
    return match;
}
