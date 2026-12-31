/* Some SPU draws contain already animated positions in world space. Match
 * the observed textured streams using UVs and position, including the matching
 * depth and shadow draws. Never touch guest memory or the original VB range. */
#define TP_SKIN_BYTES (8u*1024u*1024u)
_Alignas(64) static u8 tp_pose_scratch[TP_SKIN_BYTES];
static void tp_pose_segment(void *dst,const void *source,const void *centre,unsigned count,float ratio){
    const float *a=source,*b=centre;
    float *out=dst;
    // Exact passthrough for static components, including signs of zero.
    for(unsigned i=0;i<count;i++)
        out[i]=a[i]==b[i]?a[i]:a[i]+(b[i]-a[i])*ratio;
}
/* Stage 3: up to 19,030 vertices across the six pedestrians and mascot,
 * including their separate colour, depth and light streams in 205050. */
#define TP_SKIN_VERTICES 24576u
typedef struct {
    u32 uv[2],depth,material,link;
    float p[3];
} tp_skin_vertex;
/* Split each old 13-bit hash bucket into eight shorter chains. Each
 * packed link retains its original one-based insertion number and its
 * one-based vertex index. This preserves LIFO ties and the exact
 * 32-candidate limit even when collisions move to another chain. */
#if TP_SKIN_VERTICES>65535u
#error Skin cache link indices and insertion numbers must fit in 16 bits
#endif
typedef struct {
    tp_skin_vertex v[TP_SKIN_VERTICES];
    u32 heads[65536],count;
    uint16_t serial[8192];
} tp_skin_frame;
static inline u32 tp_skin_slot(u32 link){return (link&65535u)-1u;}
static tp_skin_frame tp_skin_cache[2];
#include "pose_seated.h"
#include "pose_sack.h"
static u32 tp_skin_count,tp_skin_pairs,tp_skin_draws,tp_skin_skips;
static int tp_skin_enabled;
static int tp_trace_skin;
/* Diagnostic only. Record the accepted skinned vertex streams just
 * before matching. No output buffers, game state or raw addresses. */
static __declspec(noinline) void tp_skin_trace_input(u32 tex,u32 z,const u8 *data,
                                                   u32 n,u32 stride,int uvslot){
    static FILE *capture;
    if(tp_history_frame>2055){
        if(capture)fclose(capture);
        capture=NULL;
        tp_trace_skin=0;
        return;
    }
    if(tp_history_frame<2030)return;
    if(!capture){
#ifdef _MSC_VER
        fopen_s(&capture,"skin-mesh.bin","wb");
#else
        capture=fopen("skin-mesh.bin","wb");
#endif
    }
    u32 h[7]={0x5450534bu,tp_history_frame,tex,z,n,stride,(u32)uvslot};
    if(!capture || fwrite(h,sizeof(h),1,capture)!=1 || fwrite(data,stride,n,capture)!=n){
        fprintf(stderr,"[tp-skin-trace] could not store frame %u\n",tp_history_frame);
        if(capture)fclose(capture);
        capture=NULL;
        tp_trace_skin=0;
    }
}
static int tp_title_skin;
static int tp_worker_skin;
/* Stage 1 has a second actor with its own helmet and board. All 16
 * captures in 013515 pair the board's differently textured colour and
 * depth draws with identical position and UV arrays. */
static inline int tp_worker_stream(u32 index,u32 tex,u32 z,u64 shader){
    if(!tp_worker_skin)return 0;
    switch(tex){
    case 0x0039c900:case 0x00467500:break;
    case 0x003bc900:if(z!=0x08d39000)return 0;break;
    case 0x02e66500:if(z==0x08d39000)return 0;break;
    default:return 0;
    }
    const tp_pose_set *s=&tp_history[index];
    if(!s->count || s->entries[0].depth!=0x08d39000 || s->entries[0].tex!=0x0b4ce000 ||
       s->entries[0].shader!=UINT64_C(0x9a132be93c06f985))return 0;
    return (z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40)) ||
           ((z==0x08d39000 || z==0x07439000) && shader==UINT64_C(0x9a132be93c06f985));
}
/* The title models arrive with preanimated positions and a stationary
 * world matrix. Identify the title backdrop before allowing these streams.
 * The small accessory uses different textures for depth and colour. */
static inline int tp_title_backdrop(u32 index){
    if(!tp_title_skin)return 0;
    const tp_pose_set *s=&tp_history[index];
    const tp_observed *first=s->entries;
    if(s->count<3 || first[0].tex!=0x001cc800 || first[1].tex!=0x000cc800 ||
       first[2].tex!=0x000cc800)return 0;
    for(int i=0;i<3;i++)if(first[i].depth!=0x08d39000 ||
        first[i].shader!=UINT64_C(0x9a132be93c06f985))return 0;
    return 1;
}
static inline int tp_title_stream(u32 index,u32 tex,u32 z,u64 shader){
    if(!tp_title_backdrop(index))return 0;
    switch(tex){
    case 0x0134de00:case 0x0136de00:case 0x01438a00:
    case 0x0132de00:case 0x015d3500:break;
    case 0x0138de00:if(z!=0x08d39000)return 0;break;
    case 0x096f9000:if(z==0x08d39000)return 0;break;
    default:return 0;
    }
    return (z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40)) ||
           ((z==0x08d39000 || z==0x07339000) && shader==UINT64_C(0x9a132be93c06f985));
}
// The Stage 2 scenery shares 0000C800 with the Stage 4 actor. A depth
// program alone cannot distinguish them. Confirm the colour program
// from the previous continuous frame before moving either depth stream.
static u32 tp_skin_last_actor,tp_skin_seen_actor;
static unsigned tp_office_last,tp_office_seen;
static int tp_legacy_office,tp_legacy_pedestrians;
static unsigned tp_walk_last,tp_walk_seen;
static inline unsigned tp_walk_part(u32 tex){
    unsigned part;
    switch(tex){
    case 0x02602c00: part=1; break;
    case 0x02e84c00: part=2; break;
    case 0x00c3cb00: part=4; break;
    case 0x02542c00: part=8; break;
    case 0x01f30a00: part=16; break;
    case 0x02f2ec00: part=32; break;
    default: return 0;
    }
    return part;
}
static inline int tp_pedestrian_stream(u32 tex,u32 z,u64 shader){
    if(tp_legacy_pedestrians || tp_legacy_stage_pose)return 0;
    unsigned part=tp_walk_part(tex);
    if(!part)return 0;
    if(z==0x06a59000 && shader==UINT64_C(0x44e0e3086ab0948f)){
        tp_walk_seen|=part;
        return tp_skin_last_actor==0x0013e900;
    }
    return tp_skin_last_actor==0x0013e900 && (tp_walk_last&part) &&
           (z==0x08d39000 || z==0x07339000) && shader==UINT64_C(0x9a132be93c06f985);
}
/* The office workers share the Stage 1 actor program but use different
 * materials. 0000C800 is also used for a different actor in Stage 4.
 * Require both the Stage 2 mascot and this material's colour pass on
 * the last continuous frame before accepting the common depth shader. */
static inline int tp_office_stream(u32 tex,u32 z,u64 shader){
    unsigned part=tex==0x0018c800?1:tex==0x00277300?2:tex==0x0000c800?4:0;
    if(!part || tp_legacy_office || tp_legacy_stage_pose)return 0;
    if(z==0x06a59000 && shader==UINT64_C(0x44e0e3086ab0948f)){
        tp_office_seen|=part;
        return tp_skin_last_actor==0x0034c900;
    }
    return tp_skin_last_actor==0x0034c900 && (tp_office_last&part) &&
           (z==0x08d39000 || z==0x07439000) && shader==UINT64_C(0x9a132be93c06f985);
}
/* The Japanese and Asian Stage 6 actor shares the western shader pair,
 * but has its own material. Keep the real material as the vertex cache key. */
static inline int tp_stage6_eastern_actor(u32 tex){
#ifdef TP_EASTERN_RELEASE
    return tex==0x027be700;
#else
    (void)tex;
    return 0;
#endif
}
static int tp_skin_confirm_actor(u32 tex,u32 z,u64 shader){
    if(tex==0x0013e900 && z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40))
        tp_skin_seen_actor=tex;
    if(tex!=0x0000c800 && tex!=0x0034c900 && !tp_stage6_eastern_actor(tex))return 1;
    if(z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40)){
        tp_skin_seen_actor=tex;
        return 1;
    }
    return tp_skin_last_actor==tex;
}
#include "pose_sign.h"
static void tp_skin_next(u32 index,u32 frame,int reset){
    if(!tp_skin_enabled)return;
    tp_sign_active[index]=0;
    tp_sky_pair.seen=tp_sky_pair.count=0;
    if(reset)tp_sign_active[1-index]=0;
    if(tp_deform_skin)tp_sack_next(index,reset);
    if(tp_pose_log && frame && (frame%60==0 || (frame>=1660 && frame<=1663)))
        fprintf(stderr,"[tp-skin] %u vertices=%u pairs=%u draws=%u skips=%u\n",
                frame,tp_skin_count,tp_skin_pairs,tp_skin_draws,tp_skin_skips);
    tp_skin_last_actor=reset?0:tp_skin_seen_actor;
    tp_skin_seen_actor=0;
    tp_office_last=reset?0:tp_office_seen;
    tp_office_seen=0;
    tp_walk_last=reset?0:tp_walk_seen;
    tp_walk_seen=0;
    if(reset)memset(tp_skin_cache,0,sizeof(tp_skin_cache));
    tp_skin_cache[index].count=0;
    memset(tp_skin_cache[index].heads,0,sizeof(tp_skin_cache[index].heads));
    memset(tp_skin_cache[index].serial,0,sizeof(tp_skin_cache[index].serial));
    tp_skin_count=tp_skin_pairs=tp_skin_draws=tp_skin_skips=0;
}
/* Keep the 24 KiB temporary and its Windows stack probe out of the
 * common rejection path. Most Stage 1 draws are rigid or screen-space. */
static __declspec(noinline) int tp_skin_vertices(u32 index,u32 tex,u32 z,
                        const u8 *data,u32 n,u32 stride,int uvslot,u8 *dst){
    if(tp_trace_skin)tp_skin_trace_input(tex,z,data,n,stride,uvslot);
    tp_skin_frame *storage=(z&TP_SIGN_TAG)?tp_sign_cache:tp_skin_cache;
    tp_skin_frame *cur=&storage[index],*prev=&storage[1-index];
    int rigid_sign=(z&TP_SIGN_TAG) && (tex==0x00d34c00 || tex==0x0002c800);
    float offsets[2048][3];
    unsigned pairs=0;
    float mean[3]={0};
    for(u32 i=0;i<n;i++){
        tp_skin_vertex *v=&cur->v[cur->count++];
        memcpy(v->p,data+i*stride,12);
        memcpy(v->uv,data+i*stride+uvslot*16,8);
        v->depth=z;v->material=tex;
        u32 key=tp_skin_bucket(v,z);
        v->link=cur->heads[key];
        cur->heads[key]=cur->count | ((u32)++cur->serial[key>>3]<<16);
        if(rigid_sign || ((z&TP_SEATED_TAG) && tex==0x00179e00))continue;
        const tp_skin_vertex *hit=NULL;
        float best=.16f;
        u32 total=prev->serial[key>>3];
        for(u32 j=prev->heads[key];j && (j>>16)+32>total;j=prev->v[tp_skin_slot(j)].link){
            const tp_skin_vertex *p=&prev->v[tp_skin_slot(j)];
            if(p->depth!=z || p->material!=tex || p->uv[0]!=v->uv[0] || p->uv[1]!=v->uv[1])continue;
            float d=0;
            for(int a=0;a<3;a++){float e=v->p[a]-p->p[a];d+=e*e;}
            /* Distances are squared and only strict improvements replace
             * the first match. A zero cannot be beaten by an older link. */
            if(d<best){best=d;hit=p;if(!d)break;}
        }
        if(hit)pairs++;
        for(int a=0;a<3;a++){
            offsets[i][a]=hit?(hit->p[a]-v->p[a])*.5f:1.f;
            if(hit)mean[a]+=offsets[i][a];
        }
    }
    if((z&TP_SEATED_TAG) && (tex==0x00179e00 || pairs*10<n*9 || n<32))
        pairs=tp_seated_offsets(prev,&cur->v[cur->count-n],n,offsets,mean);
    else if(tp_deform_skin && pairs*10<n*9 && n<=256 && tp_walk_part(tex))
        pairs=tp_seated_offsets(prev,&cur->v[cur->count-n],n,offsets,mean);
    /* Mirrored UVs can give different vertices different movements.
     * The rigid placard must have one verified rotation or keep its pose. */
    if(rigid_sign && tp_sign_rigid(cur,prev,n,offsets)){
        pairs=n;
        if(tex==0x0002c800 && z==(TP_SIGN_TAG|0x08d39000) && stride==32 && uvslot==1)
            tp_sky_save(index,cur->v+cur->count-n,n,offsets);
    }
    tp_skin_count+=n;tp_skin_pairs+=pairs;
    if(pairs*10<n*9){tp_skin_skips++;return 0;}
    for(int a=0;a<3;a++)mean[a]/=pairs;
    memcpy(dst,data,(size_t)n*stride);
    for(u32 i=0;i<n;i++){
        const float *p=cur->v[cur->count-n+i].p;
        /* Newly visible vertices use the mean displacement of the mesh. */
        const float *delta=offsets[i][0]==1.f?mean:offsets[i];
        float pos[3]={p[0]+delta[0],p[1]+delta[1],p[2]+delta[2]};
        memcpy(dst+i*stride,pos,12);
    }
    tp_skin_draws++;
    return 1;
}
static inline int tp_skin_stream(u32 tex,u32 z,u64 shader){
    /* The later mascots use the same colour and depth vertex programs.
     * Stage 2 still uses the original light atlas. */
    if(tex==0x0034c900 && !tp_legacy_stage_pose)
        return (z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40)) ||
               ((z==0x08d39000 || z==0x07439000) && shader==UINT64_C(0x9a132be93c06f985));
    if((tex==0x0013e900 || tex==0x0000c800 || tex==0x00289f00 ||
        tp_stage6_eastern_actor(tex)) && !tp_legacy_stage_pose)
        return (z==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40)) ||
               (z==0x08d39000 && shader==UINT64_C(0x9a132be93c06f985)) ||
               tp_stage_light(z,shader);
    return (tex==0x0037c900 || tex==0x00239e00) &&
           (z==0x06a59000 || z==0x08d39000 || z==0x07439000);
}
static inline int tp_skin_mesh(u32 index,u32 tex,u32 z,u64 shader,const u8 *data,u32 n,
                        u32 stride,int uvslot,u8 *dst){
    if(!tp_skin_enabled)return 0;
    if(tp_stage6_eastern_actor(tex)){
        /* Require the Stage 6 backdrop and observed colour/depth layouts
         * before allowing this allocation to contribute to pose history. */
        const tp_pose_set *s=&tp_history[index];
        const tp_observed *p=s->entries;
        if(!s->count || p->tex!=0x01ce7800 || p->depth!=0x08d39000 ||
           p->shader!=UINT64_C(0x9a132be93c06f985) || stride!=(z==0x06a59000?48u:32u))return 0;
    }
    if(tp_deform_skin && (tex==0x00c87600 || tex==0x0b940000 || tex==0x0a9ae000 ||
                          (tp_phone_motion && tex==0x00aef500)))
        return tp_sack_mesh(index,tex,z,shader,data,n,stride,uvslot,dst);
    u32 sign=tp_sign_stream(index,tex,z,shader);
    if(!sign && tp_sky_pair.count && tp_sky_pair.count==n && z==0x06a59000 &&
       tp_sky_colour(index,tex,z,shader,data,n,stride,uvslot,dst))return 1;
    if(sign){
        if(sign==0x0002c800 && z==0x08d39000){
            ++tp_sky_pair.seen;
            tp_sky_pair.count=0;
        }
        if(sign==0x0002c800 && z==0x06a59000)tp_sky_pair.count=0;
        if(uvslot<1 || (uvslot+1u)*16u>stride || n<32 || n>2048)return 0;
        if(!tp_sign_active[index]){
            tp_sign_clear(index);
            if(!tp_sign_active[1-index])tp_sign_clear(1-index);
            tp_sign_active[index]=1;
        }
        if(tp_sign_cache[index].count+n>TP_SKIN_VERTICES)return 0;
        return tp_skin_vertices(index,sign,z|TP_SIGN_TAG,data,n,stride,uvslot,dst);
    }
    /* The tag is private to the vertex cache so unverified passes or a
     * different stage reusing the same texture cannot seed the sweep. */
    int seated=tp_seated_stream(index,tex,z,shader);
    if((!seated && !tp_title_stream(index,tex,z,shader) && !tp_worker_stream(index,tex,z,shader) &&
        !tp_pedestrian_stream(tex,z,shader) && !tp_office_stream(tex,z,shader) &&
        !(tp_skin_stream(tex,z,shader) && tp_skin_confirm_actor(tex,z,shader))) ||
       uvslot<1 || (uvslot+1u)*16u>stride || n<(seated && tex==0x00239e00?12u:32u) || n>2048 ||
       tp_skin_cache[index].count+n>TP_SKIN_VERTICES)return 0;
    return tp_skin_vertices(index,tex,seated?z|TP_SEATED_TAG:z,data,n,stride,uvslot,dst);
}
