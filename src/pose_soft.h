#pragma once
/* Some SPU meshes already contain world-space positions. Their model
 * matrix can stand still while the whole object falls and deforms.
 * Track complete surfaces in the render thread's two existing pose epochs.
 * The original vertex buffer and the guest's simulation are never written. */
/* Cumulonimbus includes two 1216-vertex batches and a smaller third.
 * Leave space for several copies and their independently culled shadows. */
#define TP_SOFT_DRAWS 160u
#define TP_SOFT_STORAGE 65536u
#define TP_SOFT_POINTS 1536u

/* Mirrored clouds reuse UVs on opposite sides of the same surface. The
 * two other UVs of a triangle, in winding order, distinguish those sides.
 * Keep the lowest and highest incident pair, independent of index order.
 * Indices are local to this draw and are never compared between frames. */
typedef struct { u32 lo,hi; } tp_soft_fan;

static inline int tp_soft_pair_cmp(const tp_sack_vertex *a,u32 x,const tp_sack_vertex *b,u32 y){
    int c=memcmp(a[x>>16].uv,b[y>>16].uv,8);
    return c ? c : memcmp(a[x&65535].uv,b[y&65535].uv,8);
}

static inline void tp_soft_edge(tp_soft_fan *fan,const tp_sack_vertex *v,u32 a,u32 b){
    const u32 pair=(a<<16)|b; /* a != b, so zero is an unused slot. */
    if(!fan->lo){fan->lo=fan->hi=pair;return;}
    if(tp_soft_pair_cmp(v,pair,v,fan->lo)<0)fan->lo=pair;
    else if(tp_soft_pair_cmp(v,pair,v,fan->hi)>0)fan->hi=pair;
}

static void tp_soft_faces(tp_soft_fan *fans,const tp_sack_draw *mesh,const u32 *map,u32 refs){
    const tp_sack_vertex *v=mesh->vertices;
    const u32 n=mesh->count;
    memset(fans,0,n*sizeof(*fans));
    if(!map && refs!=n)return;
    for(u32 i=0;i+2<refs;i+=3){
        u32 a=map?map[i]:i,b=map?map[i+1]:i+1,c=map?map[i+2]:i+2;
        if(a>=n || b>=n || c>=n || a==b || a==c || b==c)continue;
        tp_soft_edge(fans+a,v,b,c);
        tp_soft_edge(fans+b,v,c,a);
        tp_soft_edge(fans+c,v,a,b);
    }
}

typedef struct {
    tp_sack_draw mesh;
    tp_soft_fan *fans;
    u32 material,pass,first,ready;
    float centre[3];
} tp_soft_draw;
typedef struct {
    tp_soft_draw draw[TP_SOFT_DRAWS];
    tp_sack_vertex vertices[TP_SOFT_STORAGE];
    tp_soft_fan faces[TP_SOFT_STORAGE];
    u32 count,used,stage;
} tp_soft_frame;
static tp_soft_frame tp_soft_frames[2];
/* Only the current epoch's positions are needed when colour follows depth. */
static float tp_soft_mid[TP_SOFT_STORAGE][3];

static void tp_soft_next(u32 index,int reset){
    tp_soft_frame *frame=tp_soft_frames+index;
    frame->count=frame->used=frame->stage=0;
    if(reset)tp_soft_frames[1-index].count=0;
}

/* An oriented pair must pick exactly one physical point on each draw.
 * Never resolve a repeated pattern by choosing the first item in a bin. */
static inline const float *tp_soft_witness(const tp_soft_draw *draw,const tp_sack_vertex *v,
                                            const tp_sack_vertex *source,u32 pair){
    const tp_sack_draw *mesh=&draw->mesh;
    const float *point=NULL;
    for(unsigned j=mesh->heads[tp_sack_key(v)];j;j=mesh->vertices[j-1].next){
        const tp_sack_vertex *p=mesh->vertices+j-1;
        if(memcmp(p->uv,v->uv,8))continue;
        const tp_soft_fan *f=draw->fans+j-1;
        if(!f->lo || (tp_soft_pair_cmp(source,pair,mesh->vertices,f->lo) &&
                      tp_soft_pair_cmp(source,pair,mesh->vertices,f->hi)))continue;
        if(point && memcmp(point,p->p,12))return NULL;
        point=p->p;
    }
    return point;
}

static inline const float *tp_soft_anchor(const tp_soft_draw *now,const tp_soft_draw *old,
                                          const tp_sack_vertex *v){
    const tp_sack_vertex *p=tp_sack_find(&old->mesh,v);
    if(!p)return NULL;
    const int mirror=now->mesh.aliases && tp_sack_find(&now->mesh,v)->ambiguous;
    if(!mirror && !p->ambiguous)return p->p;
    const tp_sack_vertex *base=now->mesh.vertices;
    const tp_soft_fan *fan=now->fans+(v-base);
    if(!fan->lo)return NULL;
    const float *match=NULL;
    for(unsigned i=0;i<(fan->lo==fan->hi ? 1u:2u);i++){
        const u32 pair=i ? fan->hi:fan->lo;
        if(mirror){
            const float *here=tp_soft_witness(now,v,base,pair);
            if(!here || memcmp(v->p,here,12))continue;
        }
        const float *prior=tp_soft_witness(old,v,base,pair);
        if(!prior)continue;
        if(match && memcmp(prior,match,12))return NULL;
        match=prior;
    }
    return match;
}

/* UV coordinates survive the guest's changing triangle visibility and
 * vertex ordering. Require shared, unambiguous witnesses across the draw.
 * A fast drop can travel farther in one tick than the spacing in a pile.
 * Reject sideways teleports from the preview and unrelated surfaces. */
static float tp_soft_score(const tp_soft_draw *d,const tp_soft_draw *prior){
    const tp_sack_draw *now=&d->mesh;
    float sum[3]={0},squares=0;
    unsigned hits=0,samples=0;
    const unsigned step=1+now->count/64;
    for(unsigned i=0;i<now->count;i+=step){
        const tp_sack_vertex *v=&now->vertices[i];
        const float *p=tp_soft_anchor(d,prior,v);
        ++samples;
        if(!p)continue;
        float d2=tp_contact_d2(p,v->p);
        if(!(d2<2.56f))continue;
        for(int a=0;a<3;a++)sum[a]+=p[a]-v->p[a];
        squares+=d2;
        ++hits;
    }
    if(hits<8 || hits*3<samples)return -1.f;
    float mean2=0;
    for(int a=0;a<3;a++){
        sum[a]/=hits;
        mean2+=sum[a]*sum[a];
    }
    float variance=squares/hits-mean2;
    if(!(variance<.12f && mean2<1.96f))return -1.f;
    if(mean2>.36f && (sum[1]<.3f || fabsf(sum[0])>.35f || fabsf(sum[2])>.35f))return -1.f;
    return mean2+4.f*fmaxf(0.f,variance);
}

static tp_soft_draw *tp_soft_match(tp_soft_frame *prev,const tp_soft_draw *d){
    tp_soft_draw *match=NULL;
    float best=100.f,second=100.f;
    for(u32 i=0;i<prev->count;i++){
        tp_soft_draw *old=prev->draw+i;
        if(old->material!=d->material || old->pass!=d->pass ||
           old->mesh.count>2*d->mesh.count || d->mesh.count>2*old->mesh.count ||
           tp_contact_d2(d->centre,old->centre)>4.f)continue;
        float score=tp_soft_score(d,old);
        if(score<0.f)continue;
        if(score<best){second=best;best=score;match=old;}
        else if(score<second)second=score;
    }
    /* Keep claimed draws in the competition. A failed match must never
     * snap to a neighbouring copy of the same asset as a second choice. */
    if(!match || match->mesh.claimed || second<best*1.2f+.0025f)return NULL;
    return match;
}

typedef struct {
    uint16_t heads[512],next[TP_SOFT_POINTS],root[TP_SOFT_POINTS];
    uint16_t unique[TP_SOFT_POINTS],anchors[TP_SOFT_POINTS];
    const float *old[TP_SOFT_POINTS];
    float delta[TP_SOFT_POINTS][3];
} tp_soft_scratch;
static tp_soft_scratch tp_soft_work;

static inline unsigned tp_soft_position_hash(const float *p){
    u32 v[3];
    memcpy(v,p,sizeof(v));
    return ((v[0]*0x9e3779b1u)^(v[1]*0x7feb352du)^(v[2]*0x846ca68bu))>>23;
}

/* Prefer adjacent, independently matched corners to a global search.
 * Two folded parts can be close in space but moving in opposite directions.
 * Only observed endpoints contribute, never earlier estimates. */
static inline int tp_soft_local_motion(const tp_soft_draw *d,tp_soft_scratch *w,u32 k){
    const tp_soft_fan *f=d->fans+k;
    if(!f->lo)return 0;
    const tp_sack_vertex *v=d->mesh.vertices;
    const u32 ids[4]={f->lo>>16,f->lo&65535,f->hi>>16,f->hi&65535};
    float sum[3]={0},weight=0.f;
    unsigned used=0;
    for(unsigned j=0;j<4;j++){
        unsigned m=w->root[ids[j]];
        if(!w->old[m])continue;
        if(j && (m==w->root[ids[0]] || (j>1 && m==w->root[ids[1]]) ||
                  (j>2 && m==w->root[ids[2]])))continue;
        float t=1.f/(tp_contact_d2(v[k].p,v[m].p)+.000001f);
        weight+=t;
        for(int a=0;a<3;a++)sum[a]+=t*w->delta[m][a];
        ++used;
    }
    if(used<2)return 0;
    for(int a=0;a<3;a++)w->delta[k][a]=sum[a]/weight;
    return 1;
}

/* Group positions duplicated along a UV seam before matching. When the
 * incident triangles have also been culled, fall back to the three nearest
 * trusted positions of the same surface. */
static int tp_soft_positions(const tp_soft_draw *d,const tp_soft_draw *prior,float (*mid)[3]){
    tp_soft_scratch *w=&tp_soft_work;
    const tp_sack_draw *now=&d->mesh;
    const tp_sack_vertex *v=now->vertices;
    unsigned count=0,hits=0;
    memset(w->heads,0,sizeof(w->heads));
    for(unsigned i=0;i<now->count;i++){
        unsigned key=tp_soft_position_hash(v[i].p),j=w->heads[key];
        while(j && memcmp(v[j-1].p,v[i].p,12))j=w->next[j-1];
        unsigned k=j ? j-1 : i;
        if(!j){
            w->unique[count++]=(uint16_t)i;
            w->next[i]=w->heads[key];
            w->heads[key]=(uint16_t)(i+1);
            w->old[i]=NULL;
        }
        w->root[i]=(uint16_t)k;
        if(!w->old[k])w->old[k]=tp_soft_anchor(d,prior,v+i);
    }
    float mean[3]={0};
    for(unsigned i=0;i<count;i++){
        unsigned k=w->unique[i];
        const float *p=w->old[k];
        if(!p || !(tp_contact_d2(p,v[k].p)<2.56f)){w->old[k]=NULL;continue;}
        for(int a=0;a<3;a++){
            w->delta[k][a]=p[a]-v[k].p[a];
            mean[a]+=w->delta[k][a];
        }
        ++hits;
    }
    if(hits<8 || hits*3<count)return 0;
    for(int a=0;a<3;a++)mean[a]/=hits;
    unsigned trusted=0,changed=0;
    for(unsigned i=0;i<count;i++){
        unsigned k=w->unique[i];
        if(!w->old[k])continue;
        /* Discard isolated false UV matches after a visibility change.
         * Keep the larger deviations during a genuine soft impact. */
        if(tp_contact_d2(w->delta[k],mean)>.64f){w->old[k]=NULL;continue;}
        w->anchors[trusted++]=(uint16_t)k;
        changed|=tp_contact_d2(w->old[k],v[k].p)>1.e-12f;
    }
    if(!changed || trusted<8 || trusted*3<count)return 0;
    for(unsigned i=0;i<count;i++){
        unsigned k=w->unique[i];
        if(w->old[k] || tp_soft_local_motion(d,w,k))continue;
        float dist[3]={1.e20f,1.e20f,1.e20f};
        unsigned near_id[3]={0};
        for(unsigned j=0;j<trusted;j++){
            unsigned m=w->anchors[j];
            float q=tp_contact_d2(v[k].p,v[m].p);
            if(q>=dist[2])continue;
            int slot=2;
            while(slot && q<dist[slot-1]){
                dist[slot]=dist[slot-1];
                near_id[slot]=near_id[slot-1];
                --slot;
            }
            dist[slot]=q;near_id[slot]=m;
        }
        float weight=0.f,offset[3]={0};
        for(int j=0;j<3;j++){
            float t=1.f/(dist[j]+.000001f);
            weight+=t;
            for(int a=0;a<3;a++)offset[a]+=t*w->delta[near_id[j]][a];
        }
        for(int a=0;a<3;a++)w->delta[k][a]=offset[a]/weight;
    }
    for(unsigned i=0;i<now->count;i++)
        for(int a=0;a<3;a++)mid[i][a]=v[i].p[a]+.5f*w->delta[w->root[i]][a];
    return 1;
}

static inline void tp_soft_write(u8 *dst,const u8 *src,u32 n,u32 stride,const float (*mid)[3]){
    memcpy(dst,src,(size_t)n*stride);
    for(u32 i=0;i<n;i++)memcpy(dst+i*stride,mid[i],12);
}

/* Reuse exactly the same midpoint in the two camera passes. Compare all
 * positions and UVs before copying. Material or draw order alone cannot
 * distinguish several copies in flight, waiting, or touching in the bin. */
static int tp_soft_colour(const tp_soft_frame *frame,u32 tex,const u8 *data,u32 n,
                          u32 stride,int uvslot,u8 *dst){
    for(u32 j=0;j<frame->count;j++){
        const tp_soft_draw *d=&frame->draw[j];
        if(d->pass!=0x08d39000 || d->material!=tex || !d->ready ||
           d->mesh.count<n || d->mesh.count>2*n)continue;
        const tp_sack_vertex *v=d->mesh.vertices;
        u32 i=0;
        for(;i<n;i++)
            if(memcmp(v[i].p,data+stride*i,12) ||
               memcmp(v[i].uv,data+stride*i+16*uvslot,8))break;
        const float (*mid)[3]=tp_soft_mid+d->first;
        if(i==n){
            tp_soft_write(dst,data,n,stride,mid);
            return 1;
        }
        /* Different culling or remap order. Resolve every corner against
         * one depth draw before touching dst, which may already contain
         * a specialised result. Both position and UV must match exactly. */
        uint16_t *order=tp_soft_work.unique;
        for(i=0;i<n;i++){
            const u8 *at=data+i*stride;
            tp_sack_vertex key;
            memcpy(key.uv,at+uvslot*16,8);
            unsigned h=d->mesh.heads[tp_sack_key(&key)];
            while(h && (memcmp(v[h-1].p,at,12) || memcmp(v[h-1].uv,key.uv,8)))h=v[h-1].next;
            if(!h)break;
            order[i]=(uint16_t)(h-1);
        }
        if(i!=n)continue;
        memcpy(dst,data,(size_t)n*stride);
        for(i=0;i<n;i++)memcpy(dst+i*stride,mid[order[i]],12);
        return 1;
    }
    return 0;
}

static __declspec(noinline) int tp_soft_mesh(u32 index,u32 tex,u32 z,u64 shader,const u8 *data,
                                             u32 n,u32 stride,int uvslot,u8 *dst,int existing,
                                             const u32 *map,u32 refs){
    const tp_pose_set *scene=&tp_history[index];
    if(!data || !tex || n<16 || n>TP_SOFT_POINTS || scene->count<2 || scene->count>=4096)
        return existing;
    const tp_observed *draw=scene->entries+scene->count-1;
    if(draw->depth!=z || draw->tex!=tex || draw->shader!=shader)return existing;
    u32 stage=tp_world_stage(scene);
    const tp_observed *view=scene->entries;
    if(!stage){
        /* The actor lookup only has Stage 1-5 textures. Seed history for
         * other perspective world views (including Stage 6) independently
         * of the actor and the camera interpolator's exact field of view.
         * Matching still requires two frames with the same base material
         * or confirmation of the camera move by the shared view path. */
        if(!view->tex || view->tex==0x00c5b900 || view->depth!=0x08d39000 ||
           view->shader!=UINT64_C(0x9a132be93c06f985) ||
           !(fabsf(tp_row_dot(view->m+12,view->m+12)-1.f)<.0001f))return existing;
        stage=view->tex|0x80000000u;
    }
    if(tex==view->tex || tex==stage)return existing;
    tp_soft_frame *cur=tp_soft_frames+index,*prev=tp_soft_frames+1-index;
    if(cur->count && cur->stage!=stage)return existing;
    cur->stage=stage;
    if(z==0x06a59000 || z==0x08d39000){
        if(memcmp(draw->m,scene->entries[0].m,64))return existing;
        if(z==0x06a59000){
            if(uvslot<1 || (u32)uvslot>=stride/16)return existing;
            return tp_soft_colour(cur,tex,data,n,stride,uvslot,dst) || existing;
        }
    }else if(z==0x07339000 || z==0x07439000){
        /* The shadow camera culls a different subset. Track its own mesh
         * only after the material appeared in this frame's world pass. */
        u32 i=0;
        for(;i<cur->count;i++)if(cur->draw[i].pass==0x08d39000 && cur->draw[i].material==tex)break;
        if(i==cur->count)return existing;
    }else return existing;
    if(shader!=UINT64_C(0x9a132be93c06f985) || stride!=32 || uvslot!=1 ||
       cur->count==TP_SOFT_DRAWS || cur->used+n>TP_SOFT_STORAGE)return existing;
    tp_soft_draw *d=cur->draw+cur->count;
    d->mesh.vertices=cur->vertices+cur->used;
    /* The full small cloud has only 358 distinct UVs for 620 points.
     * Admit these repeated keys only with a triangle stream to resolve
     * them. The legacy per-material matcher keeps its original limits. */
    const int triangles=refs && (map || refs==n);
    if(!tp_sack_record_min(&d->mesh,data,n,stride,uvslot,0,1,triangles?45u:60u))return existing;
    d->fans=cur->faces+cur->used;
    tp_soft_faces(d->fans,&d->mesh,map,refs);
    d->first=cur->used;
    d->pass=z;d->material=tex;d->ready=0;
    for(int a=0;a<3;a++){
        float sum=0.f;
        for(unsigned i=0;i<n;i++)sum+=d->mesh.vertices[i].p[a];
        d->centre[a]=sum/n;
    }
    cur->used+=n;
    cur->count++;
    float (*mid)[3]=tp_soft_mid+d->first;
    /* Only a confirmed camera step may bridge a change in the first
     * visible material when a stage lacks a known actor identifier. */
    int same_scene=prev->stage==stage ||
        (tp_view.active && ((prev->stage|stage)&0x80000000u));
    tp_soft_draw *match=same_scene ? tp_soft_match(prev,d) : NULL;
    if(match)match->mesh.claimed=1;
    if(existing){
        /* Retain the specialised paths for known items and cache the
         * result for their colour draw, including stationary seams. */
        for(u32 i=0;i<n;i++)memcpy(mid[i],dst+i*stride,12);
        d->ready=1;
        return 1;
    }
    if(!match || !tp_soft_positions(d,match,mid))return 0;
    tp_soft_write(dst,data,n,stride,mid);
    d->ready=1;
    return 1;
}

static inline int tp_render_skin(u32 index,u32 tex,u32 z,u64 shader,const u8 *data,
                                 u32 n,u32 stride,int uvslot,u8 *dst,
                                 const u32 *map,u32 refs){
    int existing=tp_skin_mesh(index,tex,z,shader,data,n,stride,uvslot,dst);
    if(!tp_deform_skin || !tp_skin_enabled || n<16 || n>TP_SOFT_POINTS)return existing;
    if(z!=0x06a59000 && z!=0x08d39000 && z!=0x07339000 && z!=0x07439000)return existing;
    return tp_soft_mesh(index,tex,z,shader,data,n,stride,uvslot,dst,existing,map,refs);
}

