#pragma once
/* Secondary scene only. A draw's leading matrix is camera * model.
 * Remove the camera step BEFORE choosing a prior object, interpolate
 * rigid motion in one coordinate system and put the shared view back.
 * History always stores the guest matrices, never our display copies. */
typedef struct { float row[4][4]; } tp_view_map;
typedef struct {
    float clip[16];
    uint16_t next,prior;
} tp_view_result;
typedef struct {
    int active,stationary;
    float mid[16],scale,bias;
    tp_view_map to_old,from_old,from_now;
    /* Geometry split between materials, depth and colour must agree on
     * all sixteen clip values, including W. Key by full current transform.
     * Indices are one-based and local to the observed frame. */
    uint16_t head[2048],shape[2048],next_shape[4096];
    tp_view_result result[4096];
} tp_view_state;
static tp_view_state tp_view;
static int tp_view_handled,tp_legacy_view_space;

/* For affine models (R,t), M.xyz = view.xyz * R and
 * M.w = view.xyz * t + view.w. Precompute target * inverse(source)
 * once for the scene. The source camera axes must be orthogonal. */
static void tp_view_map_init(tp_view_map *map,const float *src,const float *dst){
    for(int r=0;r<4;r++){
        double bias=(double)dst[4*r+3];
        for(int j=0;j<3;j++){
            double dot=0,norm=0;
            for(int c=0;c<3;c++){
                double x=(double)src[j*4+c];
                dot+=x*(double)dst[r*4+c];norm+=x*x;
            }
            double k=dot/norm;
            map->row[r][j]=(float)k;
            bias-=k*(double)src[j*4+3];
        }
        map->row[r][3]=(float)bias;
    }
}
static inline void tp_view_apply(float *dst,const tp_view_map *map,const float *m){
#if defined(TP_POSE_ROWS_SSE2)
    __m128 a=_mm_loadu_ps(m),b=_mm_loadu_ps(m+4),c=_mm_loadu_ps(m+8);
    for(int i=0;i<4;i++){
        const float *r=map->row[i];
        __m128 v=_mm_mul_ps(_mm_set1_ps(r[0]),a);
        v=_mm_add_ps(v,_mm_mul_ps(_mm_set1_ps(r[1]),b));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_set1_ps(r[2]),c));
        _mm_storeu_ps(dst+4*i,_mm_add_ps(v,_mm_set_ps(r[3],0,0,0)));
    }
#else
    for(int i=0;i<4;i++){
        const float *r=map->row[i];
        for(int j=0;j<4;j++)
            dst[i*4+j]=r[0]*m[j]+r[1]*m[j+4]+r[2]*m[j+8]+(j==3?r[3]:0);
    }
#endif
}
static inline int tp_view_perspective(const float *m){
    /* The z and w rows retain the projection's scale and offset under
     * every affine model. Exclude shadows, UI and other projections. */
    for(unsigned j=0;j<4;j++)
        if(!(fabsf(m[8+j]-tp_view.scale*m[12+j]-(j==3?tp_view.bias:0.f))<.0002f))return 0;
    return 1;
}
static inline u32 tp_view_shape_key(const tp_world_mesh *mesh,u32 tex){
    u32 a,b,c;
    memcpy(&a,mesh->xyz[0],4);memcpy(&b,mesh->xyz[1]+1,4);memcpy(&c,mesh->xyz[2]+2,4);
    return (((a^tex)*0x9e3779b1u ^ b)*0x27d4eb2du ^ c)*0xc2b2ae35u >> 21;
}
static int tp_view_prepare(const tp_pose_set *now,const tp_pose_set *prev){
    if(!tp_world_match || !tp_camera_match || tp_legacy_view_space ||
       prev->count<3 || prev->count>=4096)return 0;
    const tp_observed *x=now->entries,*y=prev->entries;
    const float *a=x->m,*b=y->m;
    if(x->depth!=0x08d39000 || x->shader!=UINT64_C(0x9a132be93c06f985) ||
       x->depth!=y->depth || x->shader!=y->shader)return 0;
    /* Culling can change the first material on a spill, even for two
     * consecutive views. A known change of stage is a cut. */
    if(x->tex!=y->tex && tp_world_stage(now) && tp_world_stage(prev) &&
       tp_world_stage(now)!=tp_world_stage(prev))return 0;
    tp_view.stationary=!memcmp(a,b,64);
    /* The room and the stages submit a bare perspective view first.
     * Require actual repeated depth and colour evidence, a common lens,
     * and a bounded turn. No assumptions about the object's texture,
     * count, depth order, position in the room or camera heading. */
    if(a[1]!=0.f || b[1]!=0.f || !(fabsf(tp_row_dot(a,a)-9.824f)<.02f &&
       fabsf(tp_row_dot(a+4,a+4)-31.05338f)<.02f &&
       fabsf(tp_row_dot(a+12,a+12)-1.f)<.00001f &&
       fabsf(tp_row_dot(b+12,b+12)-1.f)<.00001f))return 0;
    tp_view.scale=tp_row_dot(a+8,a+12)/tp_row_dot(a+12,a+12);
    tp_view.bias=a[11]-tp_view.scale*a[15];
    float test[16];
    if(!(fabsf(tp_view.scale-1.055f)<.002f && fabsf(tp_view.bias+16.44f)<.1f) ||
       !tp_view_perspective(a) || !tp_view_perspective(b) ||
       !tp_project_prior(a,b,a,test) || !tp_camera_equal(b,test))return 0;
    float trace=0.f;
    for(int j=0;j<3;j++)trace+=tp_row_dot(a+4*j,b+4*j)/tp_row_dot(a+4*j,a+4*j);
    if(!(trace>2.782f && tp_distance(b,a)<54.f) || !tp_half_pose(tp_view.mid,b,a))return 0;
    unsigned z=0,c=0;
    memset(tp_view.shape,0,sizeof(tp_view.shape));
    for(unsigned i=0;i<prev->count;i++){
        const tp_observed *p=y+i;
        if(p->depth==0x08d39000){
            u32 k=tp_view_shape_key(tp_world_meshes[1-tp_history_index]+i,p->tex);
            tp_view.next_shape[i]=tp_view.shape[k];
            tp_view.shape[k]=(uint16_t)(i+1);
        }
        if(c && z>=2)continue;
        if(p->depth==x->depth && p->shader==x->shader && !memcmp(p->m,b,64))z++;
        if(p->depth==0x06a59000 && !memcmp(p->m,b,64))c++;
    }
    if(!c || z<2)return 0;
    if(!tp_view.stationary){
        tp_view_map_init(&tp_view.to_old,a,b);
        tp_view_map_init(&tp_view.from_old,b,tp_view.mid);
        tp_view_map_init(&tp_view.from_now,a,tp_view.mid);
    }
    memset(tp_view.head,0,sizeof(tp_view.head));
    return 1;
}
static int tp_hk_panel_slot(const float *a,const float *m);
static int tp_hk_new_piece(const tp_pose_set *now,const tp_pose_set *prev,u32 i);
static inline int tp_view_same_axis(const float *p,const float *key,const float *den){
    /* Score faces may rotate and move radially. They cannot slide to
     * the next drum along their own local X axis. */
    float x=0;
    for(unsigned j=0;j<3;j++)x+=(p[4*j+3]-key[4*j+3])*key[4*j]/den[j];
    return fabsf(x)<.002f;
}
/* Use an old pose only when its object motion is supported by the
 * observation. A new piece, ambiguous draw or changed basis still gets
 * the shared camera, without inventing an old position. */
static unsigned tp_view_resolve(const tp_pose_set *now,const tp_pose_set *prev,
                                u32 h,unsigned i,float *out){
    const tp_observed *d=now->entries+i;
    const float *m=d->m;
    float key[16],den[3],half[16];
    if(tp_view.stationary){
        u32 k=tp_exact_bucket(h,m);
        for(unsigned n=prev->exact[k];n;n=prev->next_exact[n-1]){
            const tp_observed *p=prev->entries+n-1;
            if(p->shader==d->shader && p->tex==d->tex && p->depth==d->depth && !memcmp(p->m,m,64)){
                memcpy(out,m,64);
                return n;
            }
        }
        memcpy(key,m,64);
    }else tp_view_apply(key,&tp_view.to_old,m);
    unsigned pick=0,local=0;
    float best=12.25f,second=1.e9f,nearby=12.25f,other=1.e9f;
    const tp_world_mesh *mesh=tp_world_meshes[tp_history_index]+i;
    int valid=d->depth==0x08d39000 && tp_world_valid(mesh);
    int drum=tp_score_drum(now,d);
    const tp_score_sheet *sheet=tp_score_motion && d->depth==0x08d39000 ?
        tp_score_stage(now->entries[0].tex):NULL;
    int pivot=sheet && (d->tex==sheet->zpage || d->tex==sheet->zpage-0x2ce00u) ?
        tp_hk_panel_slot(now->entries[0].m,m) : 0;
    if(tp_distance_scale(key,den)){
        /* A rotating part can be closer to its stationary neighbour than
         * to its own prior pose. Require the same non-collinear triangle,
         * a bounded object step and no competing copy at similar cost. */
        if(valid){
            u32 k=tp_view_shape_key(mesh,d->tex);
            for(unsigned n=tp_view.shape[k];n;n=tp_view.next_shape[n-1]){
                const tp_observed *p=prev->entries+n-1;
                if(p->tex!=d->tex || p->shader!=d->shader ||
                   memcmp(mesh,tp_world_meshes[1-tp_history_index]+n-1,sizeof(*mesh)))continue;
                if(pivot && !tp_view_same_axis(p->m,key,den))continue;
                float dist=tp_scaled_distance(p->m,key,den);
                if(dist<nearby){other=nearby;nearby=dist;local=n;}
                else if(dist<other && (!local || memcmp(p->m,prev->entries[local-1].m,64)))other=dist;
            }
            if(local && nearby<.25f && nearby<other*.8f){
                pick=local;best=nearby;second=other;
            }
        }
        for(int n=pick?0:prev->heads[h];n;n=prev->entries[n-1].link){
            const tp_observed *p=prev->entries+n-1;
            if(p->shader!=d->shader || p->depth!=d->depth || p->tex!=d->tex)continue;
            if(pivot && !tp_view_same_axis(p->m,key,den))continue;
            /* The two layers on an upper pivot have separate centres.
             * When culling changed its first visible triangle, keep a
             * rotating front face off the stationary backing. */
            if(pivot>=37 && pivot<=42 &&
               !(fabsf(p->m[3]-key[3])<.00025f && fabsf(p->m[7]-key[7])<.00025f &&
                 fabsf(p->m[11]-key[11])<.00025f && fabsf(p->m[15]-key[15])<.00025f))continue;
            if(drum && !(fabsf(m[19]-p->m[19])<.0001f &&
                         fabsf(m[23]-p->m[23])<.0001f &&
                         fabsf(m[27]-p->m[27])<.0001f))continue;
            float dist=tp_scaled_distance(p->m,key,den);
            if(dist<1.e-9f && tp_camera_equal(p->m,key)){best=dist;pick=(unsigned)n;second=1.f;break;}
            if(dist<best){second=best;best=dist;pick=(unsigned)n;}
            else if(dist<second && (!pick || memcmp(p->m,prev->entries[pick-1].m,64)))second=dist;
        }
        /* Local geometry can break a close tie, but an identical copy
         * elsewhere in the pile must not pull this draw across the bin. */
        if(local && nearby<=best*1.5f+.0001f && nearby<=other*.8f){
            pick=local;best=nearby;second=other;
        }
        if(pick && best<=second*.8f){
            const float *p=prev->entries[pick-1].m;
            if(!tp_view.stationary && best<1.e-9f && tp_camera_equal(p,key)){
                tp_view_apply(out,&tp_view.from_now,m);
                return pick;
            }
            /* A proved new shard has no pose on the intact parent.
             * Apply this decision once, before caching either pass. */
            if(valid && !local){
                tp_pose_links[i]=(int)pick;
                if(tp_hk_new_piece(now,prev,i)){
                    if(tp_view.stationary)memcpy(out,m,64);
                    else tp_view_apply(out,&tp_view.from_now,m);
                    return 0;
                }
            }
            if(tp_half_pose(half,p,key)){
                if(tp_view.stationary)memcpy(out,half,64);
                else tp_view_apply(out,&tp_view.from_old,half);
                return pick;
            }
        }
    }
    if(tp_view.stationary)memcpy(out,m,64);
    else tp_view_apply(out,&tp_view.from_now,m);
    return 0;
}

static int tp_view_pose(const tp_pose_set *now,const tp_pose_set *prev,
                        u32 h,float *out){
    const unsigned i=now->count-1;
    const tp_observed *d=now->entries+i;
    if((d->depth!=0x08d39000 && d->depth!=0x06a59000) ||
       !tp_view_perspective(d->m))return 0;
    const float *m=d->m;
    unsigned prior;
    if(!memcmp(m,now->entries[0].m,64)){
        memcpy(out,tp_view.mid,64);
        prior=1;
    }else{
        unsigned k=tp_exact_bucket(0,m);
        unsigned n=tp_view.head[k];
        while(n && memcmp(m,now->entries[n-1].m,64))n=tp_view.result[n-1].next;
        if(!n){
            tp_view_result *r=tp_view.result+i;
            r->prior=(uint16_t)tp_view_resolve(now,prev,h,i,r->clip);
            r->next=tp_view.head[k];
            n=tp_view.head[k]=(uint16_t)(i+1);
        }
        const tp_view_result *r=tp_view.result+n-1;
        memcpy(out,r->clip,64);
        prior=r->prior;
    }
    tp_view_handled=1;
    if(tp_view.stationary && !memcmp(out,m,64))return 0;
    /* Clip matrices may be shared, other shader constants may not.
     * Depth programs do not consume a model or normal matrix. */
    memcpy(out+16,m+16,128);
    tp_pose_links[i]=-2;
    if(prior){
        const float *old=prev->entries[prior-1].m;
        u32 k=tp_exact_bucket(h,old);
        for(unsigned n=prev->exact[k];n;n=prev->next_exact[n-1]){
            const tp_observed *p=prev->entries+n-1;
            if(p->shader!=d->shader || p->tex!=d->tex || p->depth!=d->depth ||
               memcmp(old,p->m,64))continue;
            tp_pose_links[i]=(int)n;
            if(d->depth==0x06a59000 && memcmp(m+16,p->m+16,128)){
                for(int j=16;j<48;j++){
                    float a=p->m[j],b=m[j];
                    out[j]=(fabsf(a)<100000.f && fabsf(b)<100000.f)?(a+b)*.5f:b;
                }
                tp_rigid_lighting(out,p->m,m,d->shader);
            }
            break;
        }
    }
    if(d->depth==0x06a59000)tp_moves++;
    else tp_zmoves++;
    return 1;
}
