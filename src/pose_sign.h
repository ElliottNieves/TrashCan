#pragma once
/* The second mascot holds the OUT or stage placard. Keep this stream
 * out of the pedestrian cache so an appearance cannot exhaust geometry
 * capacity or disturb another actor's bounded UV history. */
#define TP_SIGN_TAG 0x40000000u
static int tp_sign_skin,tp_sign_active[2];
static tp_skin_frame tp_sign_cache[2];
static inline u32 tp_sign_stream(u32 index,u32 tex,u32 z,u64 shader){
    if(!tp_sign_skin || tp_legacy_stage_pose)return 0;
    /* 5-2A uses the same sign with a different print. Its shadow
     * is culled separately. Colour requires exact depth correspondence. */
    int sky=tex==0x000d7400 || tex==0x0002c800 || tex==0x037ae300 ||
            (z==0x07339000 && tex==0x0378e300);
    if(!sky && (tp_skin_last_actor!=0x0013e900 ||
       (tex!=0x00d14c00 && tex!=0x00ddf800 && tex!=0x00d34c00 &&
        tex!=0x051cca00 && tex!=0x051eca00 && tex!=0x0520ca00)))return 0;
    const tp_pose_set *s=&tp_history[index];
    if(!s->count || s->entries[0].tex!=(sky?0x0a46c000u:0x0247e100u) ||
       s->entries[0].depth!=0x08d39000 || s->entries[0].shader!=UINT64_C(0x9a132be93c06f985))return 0;
    if(z==0x06a59000){
        if(shader!=UINT64_C(0xdc80e67f96a16a40))return 0;
    }else if((z!=0x08d39000 && z!=0x07339000) || shader!=UINT64_C(0x9a132be93c06f985))return 0;
    if(sky){
        /* The Stage 5 transition uses the existing actor stream for
         * 0000c800. Only its helmet and placard need the additional path. */
        if(tex==0x000d7400)return tex;
        if(z==0x08d39000)return tex==0x0002c800?tex:0;
        return tex==0x037ae300 || tex==0x0378e300 ? 0x0002c800:0;
    }
    if(tex==0x00d14c00 || tex==0x00ddf800)return tex;
    if(z==0x08d39000)return tex==0x00d34c00?tex:0;
    /* One texture per strike; all three have the same depth material.
     * Only position is animated; keep the current printed text and UVs. */
    return (tex==0x051cca00 || tex==0x051eca00 || tex==0x0520ca00)?0x00d34c00:0;
}
static inline void tp_sign_clear(u32 index){
    tp_skin_frame *s=&tp_sign_cache[index];
    s->count=0;
    memset(s->heads,0,sizeof(s->heads));
    memset(s->serial,0,sizeof(s->serial));
}
/* During the raise, the placard rotates far enough for its tips to cross
 * the ordinary per-vertex limit. Fit one rigid movement using unique UVs.
 * Check the result against the other positions, including mirrored UVs. */
static const float *tp_sign_prior(const tp_skin_frame *s,const tp_skin_vertex *v,
                                  const float *expected){
    const float *pos=NULL;
    for(u32 j=s->heads[tp_skin_bucket(v,v->depth)];j;j=s->v[tp_skin_slot(j)].link){
        const tp_skin_vertex *p=&s->v[tp_skin_slot(j)];
        if(p->material!=v->material || p->depth!=v->depth || memcmp(v->uv,p->uv,8))continue;
        if(!expected){
            if(pos)return NULL;
            pos=p->p;
        }else{
            float d[3];
            for(int k=0;k<3;k++)d[k]=p->p[k]-expected[k];
            if(tp_row_dot(d,d)<4.e-8f)return p->p;
        }
    }
    return pos;
}
static void tp_sign_cross(float *out,const float *x,const float *y){
    out[0]=x[1]*y[2]-x[2]*y[1];
    out[1]=x[2]*y[0]-x[0]*y[2];
    out[2]=x[0]*y[1]-x[1]*y[0];
}
static int tp_sign_axes(float axes[3][3],const float *centre,const float *p,const float *q){
    float d[3];
    for(int k=0;k<3;k++){
        axes[0][k]=p[k]-centre[k];
        d[k]=q[k]-centre[k];
    }
    tp_sign_cross(axes[2],axes[0],d);
    for(int i=0;i<=2;i+=2){
        float len=tp_row_dot(axes[i],axes[i]);
        if(!(len>.0001f && len<100.f))return 0;
        float scale=1.f/sqrtf(len);
        for(int k=0;k<3;k++)axes[i][k]*=scale;
    }
    tp_sign_cross(axes[1],axes[2],axes[0]);
    return 1;
}
static __declspec(noinline) int tp_sign_rigid(const tp_skin_frame *cur,const tp_skin_frame *prev,
                                               u32 n,float (*offsets)[3]){
    if(n<32 || n>128)return 0;
    const tp_skin_vertex *v=cur->v+cur->count-n;
    const float *old[128]={0};
    float a[3]={0},b[3]={0};
    unsigned count=0;
    for(u32 i=0;i<n;i++){
        if(!tp_sign_prior(cur,v+i,NULL) || !(old[i]=tp_sign_prior(prev,v+i,NULL)))continue;
        for(int k=0;k<3;k++){a[k]+=v[i].p[k];b[k]+=old[i][k];}
        count++;
    }
    if(count<8)return 0;
    for(int k=0;k<3;k++){a[k]/=count;b[k]/=count;}
    /* Span two non-collinear directions about the matched centroid. */
    int choice[2]={-1,-1};
    float first[3]={0};
    for(int axis=0;axis<2;axis++){
        float best=.0001f;
        for(u32 i=0;i<n;i++)if(old[i]){
            float d[3],cross[3];
            for(int k=0;k<3;k++)d[k]=v[i].p[k]-a[k];
            if(axis)tp_sign_cross(cross,first,d);
            float area=axis?tp_row_dot(cross,cross):tp_row_dot(d,d);
            if(area>best){
                best=area;choice[axis]=(int)i;
                if(!axis)memcpy(first,d,sizeof(first));
            }
        }
        if(choice[axis]<0)return 0;
    }
    int p=choice[0],q=choice[1];
    float A[3][3],B[3][3];
    if(!tp_sign_axes(A,a,v[p].p,v[q].p) || !tp_sign_axes(B,b,old[p],old[q]))return 0;
    float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},R[16]={0},half[16];
    R[15]=1.f;
    for(int y=0;y<3;y++)for(int x=0;x<3;x++)
        for(int j=0;j<3;j++)R[4*y+x]+=B[j][y]*A[j][x];
    if(!(R[0]+R[5]+R[10]>2.85f) || !tp_half_pose(half,identity,R))return 0;
    unsigned verified=0;
    unsigned char direct[128]={0};
    for(u32 i=0;i<n;i++){
        float d[3],predicted[3],step[3];
        for(int k=0;k<3;k++)d[k]=v[i].p[k]-a[k];
        for(int k=0;k<3;k++){
            predicted[k]=b[k]+tp_row_dot(R+4*k,d);
            step[k]=v[i].p[k]-predicted[k];
            offsets[i][k]=.5f*(a[k]+b[k])+tp_row_dot(half+4*k,d)-v[i].p[k];
        }
        if(!(tp_row_dot(step,step)<1.f && tp_row_dot(offsets[i],offsets[i])<.36f))return 0;
        if(tp_sign_prior(prev,v+i,predicted)){direct[i]=1;verified++;}
        else if(old[i])return 0;
    }
    if(10*verified>=9*n)return 1;
    if(10*verified<8*n)return 0;
    /* At a texture seam an additional UV can refer to an identical
     * position already verified with its original UV in this draw. */
    for(u32 i=0;i<n;i++)if(!direct[i])
        for(u32 j=0;j<n;j++)if(direct[j] && !memcmp(v[i].p,v[j].p,12)){
            verified++;break;
        }
    return 10*verified>=9*n;
}

/* The Stage 5 placard changes its printed texture with the route. The
 * camera-depth draw uses one fixed material in every variant. Reuse its
 * proven rigid positions only when the *current* colour upload has the
 * same view and exactly the same ordered XYZ and UV, including seams.
 * Keep a CPU copy: the display buffer is write-combined GPU upload memory. */
static struct {
    unsigned seen,count,index;
    const tp_skin_vertex *source;
    float view[16],half[128][3];
} tp_sky_pair;

static const float *tp_sky_view(u32 index,u32 tex,u32 z,u64 shader){
    const tp_pose_set *s=&tp_history[index];
    if(s->count<2 || s->count>=4096)return NULL;
    const tp_observed *anchor=s->entries,*d=&s->entries[s->count-1];
    if(anchor->tex!=0x0a46c000 || anchor->depth!=0x08d39000 ||
       anchor->shader!=UINT64_C(0x9a132be93c06f985) ||
       d->tex!=tex || d->shader!=shader || d->depth!=z)return NULL;
    return d->m;
}
static void tp_sky_save(u32 index,const tp_skin_vertex *v,u32 n,const float (*offsets)[3]){
    if(tp_sky_pair.seen!=1 || n<32 || n>128)return;
    const float *m=tp_sky_view(index,0x0002c800,0x08d39000,UINT64_C(0x9a132be93c06f985));
    if(!m)return;
    tp_sky_pair.index=index;
    tp_sky_pair.source=v;
    memcpy(tp_sky_pair.view,m,sizeof(tp_sky_pair.view));
    for(u32 i=0;i<n;i++)for(int j=0;j<3;j++)
        tp_sky_pair.half[i][j]=v[i].p[j]+offsets[i][j];
    tp_sky_pair.count=n;
}
static int tp_sky_colour(u32 index,u32 tex,u32 z,u64 shader,const u8 *data,
                         u32 n,u32 stride,int uvslot,u8 *dst){
    if(!tp_sign_skin || tp_legacy_stage_pose || tp_sky_pair.seen!=1 ||
       tp_sky_pair.index!=index || !n || n!=tp_sky_pair.count ||
       !tex || tex==0x0000c800 || tex==0x0002c800 || tex==0x000d7400 ||
       z!=0x06a59000 || shader!=UINT64_C(0xdc80e67f96a16a40) ||
       stride!=48 || uvslot!=2 || !data || !dst)return 0;
    const float *m=tp_sky_view(index,tex,z,shader);
    if(!m || memcmp(m,tp_sky_pair.view,sizeof(tp_sky_pair.view)))return 0;
    for(u32 i=0;i<n;i++){
        const tp_skin_vertex *v=tp_sky_pair.source+i;
        if(memcmp(v->p,data+i*stride,12) || memcmp(v->uv,data+i*stride+32,8))return 0;
    }
    memcpy(dst,data,(size_t)n*stride);
    for(u32 i=0;i<n;i++)memcpy(dst+i*stride,tp_sky_pair.half[i],12);
    tp_sky_pair.count=0;
    tp_skin_count+=n;tp_skin_pairs+=n;tp_skin_draws++;
    if(tp_pose_log){
        static unsigned matches;
        unsigned count=++matches;
        if(!(count&(count-1)))fprintf(stderr,"[tp-sign-colour] frame=%u tex=%08x n=%u count=%u\n",
            tp_history_frame,tex,n,count);
    }
    return 1;
}
