#include "pose_math.h"
#include "overlay_motion.h"
/* Read-only observations of submitted transforms. A changing triangle count or
 * streaming vertex address does not identify an object in the SPU output. */
typedef struct {
    u64 shader;
    u32 tex, depth;
    float m[48];
    int link, used;
} tp_observed;
typedef struct {
    tp_observed entries[4096];
    int heads[1024];
    /* Parallel chain for unchanged poses. Same last-in-first-out order as
     * heads, including duplicate geometry with different secondary data. */
    uint16_t exact[2048],next_exact[4096];
    /* Reverse links for removing a consumed pose from a material chain. */
    uint16_t back[4096];
    /* Only the stationary-pose search consumes this copy. Depth, camera
     * and fragment witnesses still see the complete original chains. */
    uint16_t available[2048],next_available[4096];
    unsigned count;
} tp_pose_set;
static tp_pose_set tp_history[2];
static unsigned tp_history_frame, tp_history_index, tp_draws, tp_moves, tp_zmoves, tp_shadows;
static int tp_identity, tp_pose_log, tp_white_fade;
static unsigned tp_fry_material[3];
/* Stages 3 and 4 use a different light atlas. Only the depth program observed
 * with an orthographic transform is eligible on this surface. */
static int tp_legacy_stage_pose;
static inline int tp_stage_light(u32 depth,u64 shader){
    return depth==0x07339000 && !tp_legacy_stage_pose &&
           shader==UINT64_C(0x9a132be93c06f985);
}
#include "pose_skin.inc"
static u32 tp_pose_vb;
/* Positive entries identify a validated previous endpoint in this scene.
 * The optional drop audit adds negative rejection codes, never candidates. */
static int tp_fall_trace,tp_legacy_split;
static int tp_legacy_menu_view;
static int tp_pose_links[4096];
static inline u32 tp_material_bucket(u32 depth,u32 tex,u64 shader){
    return (u32)((((u64)(tex>>5)^shader^(depth>>12))*11400714819323198485ull)>>54);
}
static inline u32 tp_exact_bucket(u32 h,const float *m);
#include "pose_camera.h"
#include "pose_score.h"
#include "pose_world.h"
#include "pose_return.h"
#include "pose_camera_midpoint.h"
#include "pose_surface_camera.h"
#include "pose_recovery.h"
#include "pose_view.h"
#include "pose_soft.h"
static unsigned tp_shared_poses;
// A second host present can retire the same snapshot without any new draws.
// Observe only actual enqueues and duplicates of pose-capable snapshots.
// Every new scene consumes the evidence, including the normal +1 case.
static struct {
    unsigned frame,id;
    int queued,repeated;
} tp_pose_gap;
static void tp_pose_note_present(unsigned frame,unsigned id,int duplicate){
    if(!duplicate){
        tp_pose_gap.frame=frame;
        tp_pose_gap.id=id;
        tp_pose_gap.queued=(frame==tp_history_frame && tp_draws!=0);
        tp_pose_gap.repeated=0;
        return;
    }
    tp_pose_gap.repeated=tp_pose_gap.queued && frame==tp_pose_gap.frame+1 &&
                         tp_history_frame==tp_pose_gap.frame && id==tp_pose_gap.id;
    tp_pose_gap.queued=0;
}
#ifdef CB_RING_BYTES
int tp_visible_fade(void){
    return tp_white_fade && !tp_identity && tp_history_frame==g_ld_frames;
}
unsigned tp_visible_stage(void){
    if(tp_history_frame!=g_ld_frames || tp_identity || tp_draws<500)return 0;
    const tp_pose_set *s=&tp_history[tp_history_index];
    const unsigned actor=tp_world_stage(s);
    if(actor || s->count<3)return actor;
    /* Stage 6 has no unique actor ID. Use its three opening depth draws
     * for pacing only. Do not route geometry through another stage. */
#ifdef TP_EASTERN_RELEASE
    const u32 backdrop=0x01ce7800;
#else
    const u32 backdrop=0x0c674000;
#endif
    for(unsigned i=0;i<3;i++){
        const tp_observed *p=&s->entries[i];
        if(p->tex!=backdrop || p->depth!=0x08d39000 ||
           p->shader!=UINT64_C(0x9a132be93c06f985))return 0;
    }
    return backdrop;
}
int tp_busy_pose(void){
    if(tp_identity || tp_history_frame!=g_ld_frames)return 0;
    if(tp_moving_pile(tp_draws,tp_moves,tp_zmoves))return 1;
    return tp_settled_pile(tp_world_stage(&tp_history[tp_history_index]),
                           tp_world_stage(&tp_history[1-tp_history_index]),
                           tp_draws,tp_moves,tp_zmoves,tp_shadows);
}
/* Only the main menu room uses this atlas, depth surface and colour
 * program together. Ignore stale geometry on a movie or loading screen. */
int tp_menu_room(void){
    if(tp_history_frame!=g_ld_frames || !tp_draws)return 0;
    if(tp_title_backdrop(tp_history_index))return 2;
    const tp_pose_set *s=&tp_history[tp_history_index];
    const u64 ps=UINT64_C(0xb2729beb46a44e98);
    const u32 z=0x06a59000,tex=0x00c5b900;
    unsigned count=0;
    for(int n=s->heads[tp_material_bucket(z,tex,ps)];n;n=s->entries[n-1].link){
        const tp_observed *e=s->entries+n-1;
        if(e->tex==tex && e->depth==z && e->shader==ps && ++count>=3)return 1;
    }
    return 0;
}
// Called synchronously by Pacer::publish, before g_ld_frames advances.
// A later missing guest ID is still a cut for the display's continuity gate.
void tp_pose_published(unsigned id,int duplicate){
    static int legacy=-1;
    if(legacy<0){
        legacy=getenv("TP_LEGACY_POSE_GAP")!=NULL;
        tp_legacy_split=getenv("TP_LEGACY_POSE_SPLIT")!=NULL;
        tp_legacy_pose_cpu=getenv("TP_LEGACY_POSE_CPU")!=NULL;
        tp_legacy_stage_pose=getenv("TP_LEGACY_STAGE_POSE")!=NULL;
        tp_legacy_menu_view=getenv("TP_LEGACY_MENU_VIEW")!=NULL;
        tp_legacy_view_space=getenv("TP_LEGACY_VIEW_SPACE")!=NULL;
        tp_legacy_office=getenv("TP_LEGACY_OFFICE")!=NULL;
        tp_legacy_pedestrians=getenv("TP_LEGACY_PEDESTRIANS")!=NULL;
        tp_camera_match=getenv("TP_CAMERA_MATCH")!=NULL;
        tp_score_motion=getenv("TP_SCORE_MOTION")!=NULL;
        tp_return_camera=getenv("TP_RETURN_CAMERA")!=NULL;
        tp_world_match=getenv("TP_WORLD_MATCH")!=NULL;
        tp_world_trace=getenv("TP_TRACE_MESH")!=NULL;
        tp_legacy_sweep=getenv("TP_LEGACY_SWEEP")!=NULL;
        tp_title_skin=getenv("TP_TITLE_SKIN")!=NULL;
        tp_seated_skin=getenv("TP_SEATED_SKIN")!=NULL;
        tp_deform_skin=getenv("TP_DEFORM_SKIN")!=NULL;
        const char *coffin=getenv("TP_COFFIN_MOTION");
        tp_coffin_motion=coffin && !strcmp(coffin,"1");
        const char *phone=getenv("TP_PHONE_MOTION");
        tp_phone_motion=phone && !strcmp(phone,"1");
        tp_legacy_phone_contact=getenv("TP_LEGACY_PHONE_CONTACT")!=NULL;
        const char *phone_shape=getenv("TP_PHONE_SHAPE");
        tp_phone_shape_enabled=tp_phone_motion && !tp_legacy_phone_contact &&
                               phone_shape && !strcmp(phone_shape,"1");
        tp_shared_camera=getenv("TP_SHARED_CAMERA")!=NULL;
        tp_static_fragment=getenv("TP_STATIC_FRAGMENT")!=NULL;
        tp_sign_skin=getenv("TP_SIGN_SKIN")!=NULL;
        tp_trace_skin=getenv("TP_TRACE_SKIN")!=NULL;
        tp_worker_skin=tp_world_match && !getenv("TP_LEGACY_WORKER_SKIN");
    }
    if(!legacy && !tp_identity)tp_pose_note_present(g_ld_frames,id,duplicate);
}
#endif
#ifdef CB_RING_BYTES
/* Diagnostic only. Capture accepted geometry once per frame before its set
 * is reused. Do not put any extra work on the per-draw path. */
extern unsigned cellGcm_flip_request_count(void);
static void tp_capture_pose_frame(void){
    static int enabled=-1,started,menu,penalty;
    static u32 request;
    extern unsigned tp_work_read(unsigned,unsigned*);
    extern void tp_work_arm(unsigned,unsigned);
    static const char *dir;
    if(enabled<0){
        dir=getenv("TP_WORK_DIR");
        menu=getenv("TP_TRACE_MENU")!=NULL;
        penalty=getenv("TP_TRACE_PENALTY")!=NULL;
        tp_fall_trace=!dir && tp_pose_log && (menu || penalty || getenv("TP_TRACE_FALL")!=NULL);
        enabled=dir || tp_fall_trace || (tp_pose_log && getenv("TP_BENCH_POSES")!=NULL);
    }
    if(!enabled)return;
    u32 r=request;
    request=cellGcm_flip_request_count();
    if(tp_fall_trace){
        if(!(tp_pose_gap.queued || tp_pose_gap.repeated))return;
        r=tp_pose_gap.id;
        if(penalty ? (r<3300 || r>4650) :
           menu ? (r<700 || r>1510) : (r<1550 || r>2940))return;
    }else if(dir){
        if(tp_draws>=1250)tp_work_arm(request,tp_draws);
        unsigned base;
        if(!tp_work_read(r,&base) || r-base>=5)return;
    }else if(!((r>=5600 && r<5605) || (r>=6500 && r<6505) || (r>=7200 && r<7205)))return;
    const tp_pose_set *s=&tp_history[tp_history_index];
    const u32 hdr[4]={tp_fall_trace?0x50534532u:0x50534531u,r,tp_history_frame,s->count};
    char path[180];
    int len=snprintf(path,sizeof(path),"%s/%s",dir?dir:".",tp_fall_trace?"pose-fall.bin":"pose-input.bin");
    if(len<0 || (size_t)len>=sizeof(path))return;
    FILE *f=fopen(path,started?"ab":"wb");
    int ok=f && fwrite(hdr,sizeof(hdr),1,f)==1 &&
        fwrite(s->entries,sizeof(s->entries[0]),s->count,f)==s->count;
    if(ok && tp_fall_trace)ok=fwrite(tp_pose_links,sizeof(int),s->count,f)==s->count;
    if(f && fclose(f))ok=0;
    if(ok && tp_fall_trace && tp_world_trace){
        const u32 mesh[4]={0x54504d31u,r,tp_history_frame,s->count};
        FILE *gmesh=fopen("pose-mesh.bin",started?"ab":"wb");
        ok=gmesh && fwrite(mesh,sizeof(mesh),1,gmesh)==1 &&
            fwrite(tp_world_meshes[tp_history_index],sizeof(tp_world_mesh),s->count,gmesh)==s->count;
        if(gmesh && fclose(gmesh))ok=0;
    }
    fprintf(stderr,"[tp-pose-capture] request=%u frame=%u entries=%u ok=%d\n",
            r,tp_history_frame,s->count,ok);
    if(!ok)enabled=0;
    started=1;
}
#endif
static void tp_pose_next(unsigned frame){
    if(frame==tp_history_frame)return;
#ifdef CB_RING_BYTES
#ifdef TP_MIRRORS
    if(tp_banks>=2)tp_prepare_views(tp_banks,tp_ratios);
#endif
    tp_capture_pose_frame();
#endif
    if(tp_pose_log && tp_draws)
        fprintf(stderr,"[tp-scene] %u draws=%u color=%u depth=%u shadow=%u\n",
            tp_history_frame,tp_draws,tp_moves,tp_zmoves,tp_shadows);
    if(tp_pose_log && (tp_fry_material[0] || tp_fry_material[1] || tp_fry_material[2]))
        fprintf(stderr,"[tp-material] %u 002f4900 %u %u %u\n",
            tp_history_frame,tp_fry_material[0],tp_fry_material[1],tp_fry_material[2]);
    memset(tp_fry_material,0,sizeof(tp_fry_material));
    tp_history_index^=1;
    tp_pose_vb=0;
    tp_white_fade=0;
    int gap=frame!=tp_history_frame+1;
    int keep=frame==tp_history_frame+2 && tp_pose_gap.repeated &&
             tp_pose_gap.frame==tp_history_frame;
    if(tp_pose_log && gap && tp_draws)
        fprintf(stderr,"[tp-pose-gap] previous=%u next=%u id=%u kept=%d\n",
                tp_history_frame,frame,tp_pose_gap.id,keep);
    memset(&tp_pose_gap,0,sizeof(tp_pose_gap));
    int reset=gap && !keep;
    tp_skin_next(tp_history_index,tp_history_frame,reset);
    if(tp_skin_enabled && tp_deform_skin)tp_soft_next(tp_history_index,reset);
    tp_camera_index.ready=0;
    tp_pan.state=0;
    tp_view.active=tp_view_handled=0;
    tp_camera_mid.ready=0;
    tp_world_actor[tp_history_index]=0;
    if(tp_world_match)memset(tp_world_claim,0,sizeof(tp_world_claim));
    if(reset)tp_world_actor[1-tp_history_index]=0;
    tp_pose_set *dst=&tp_history[tp_history_index];
    if(reset)memset(tp_history,0,sizeof(tp_history));
    memset(dst->heads,0,sizeof(dst->heads));
    memset(dst->exact,0,sizeof(dst->exact));
    dst->count=0;
    tp_history_frame=frame;
    tp_draws=tp_moves=tp_zmoves=tp_shadows=0;
}
static inline u32 tp_exact_bucket(u32 h,const float *m){
    u32 a,b,c,d;
    memcpy(&a,m,4);memcpy(&b,m+3,4);memcpy(&c,m+7,4);memcpy(&d,m+11,4);
    h=(d^h)*0x85ebca6bu;
    h=(c^h)*0x9e3779b1u;
    h=(b^h)*0x27d4eb2du;
    return ((a^h)*0xc2b2ae35u)>>21;
}
/* Prune only the previous frame's search list. The remaining candidates
 * retain the same order, including ties. The separate exact list still
 * uses the original used flag to distinguish duplicate poses. */
static inline void tp_consume_pose(tp_pose_set *s,tp_observed *p,u32 h){
    uint16_t before=s->back[p-s->entries];
    if(before)s->entries[before-1].link=p->link;
    else s->heads[h]=p->link;
    if(p->link)s->back[p->link-1]=before;
    p->used=1;
}
/* In the Stage 3 barrel stream the same rigid part can be split into
 * three draws after two in the preceding frame. Reuse a pose only after
 * two distinct matches agree bit for bit on BOTH complete endpoints.
 * Never consume a third object or use this on an ambiguous candidate. */
static inline int tp_same_endpoint(const tp_observed *a,const tp_observed *b){
    return a->shader==b->shader && a->tex==b->tex && a->depth==b->depth &&
           !memcmp(a->m,b->m,sizeof(a->m));
}
static tp_observed *tp_split_endpoint(tp_pose_set *now,tp_pose_set *prev){
    if(tp_legacy_split || now->count<3)return NULL;
    unsigned i=now->count-1;
    const tp_observed *d=&now->entries[i];
    if(!((d->depth==0x06a59000 && d->shader==UINT64_C(0xc121a02fd0c6817f)) ||
         (d->depth==0x08d39000 && d->shader==UINT64_C(0x9a132be93c06f985))))return NULL;
    int a=tp_pose_links[i-2],b=tp_pose_links[i-1];
    if(a<=0 || b<=0 || a==b || (unsigned)a>prev->count || (unsigned)b>prev->count ||
       !tp_same_endpoint(d,d-1) || !tp_same_endpoint(d,d-2))return NULL;
    tp_observed *left=&prev->entries[a-1],*right=&prev->entries[b-1];
    if(!left->used || !right->used || !tp_same_endpoint(left,right))return NULL;
    // Repeating the second link prevents a further reuse on a fourth draw.
    return right;
}
/* The menu uses one atlas for a static world and a slightly rotated
 * part at the exact same origin. Across the captured camera turn the
 * first view has no Y component in its X row, the second has a small
 * positive one. The depth pass does not include a separate model basis.
 * Distinguish these two views before measuring movement. Unrecognized
 * views, cuts, or ties within a view retain the usual rejection rules. */
static inline int tp_menu_basis(const float *m){
    if(!(m[0]>2.86f && m[0]<3.15f && m[5]>5.56f && m[5]<5.58f))return 0;
    if(m[1]==0.f)return 1;
    return m[1]>.00072f && m[1]<.00080f ? 2 : 0;
}
static inline int tp_menu_stream(u32 z,u32 tex,u64 shader){
    return tex==0x00c5b900 && !tp_legacy_menu_view &&
        ((z==0x06a59000 && shader==UINT64_C(0xb2729beb46a44e98)) ||
         (z==0x08d39000 && shader==UINT64_C(0x9a132be93c06f985)));
}
static int tp_normal_pose(u32 depth,u32 tex,u64 shader,const float *m,float *out,const tp_world_mesh *geometry){
    if(tp_identity)return 0;
    if(depth!=0x06a59000 && depth!=0x08d39000 && depth!=0x07439000 &&
       (!tp_stage_light(depth,shader) || m[12]!=0 || m[13]!=0 || m[14]!=0 || m[15]!=1))return 0;
    tp_pose_set *now=&tp_history[tp_history_index],*prev=&tp_history[1-tp_history_index];
    if(now->count>=4096)return 0;
    for(int i=0;i<16;i++)if(!(fabsf(m[i])<100000.f))return 0;
    u32 h=tp_material_bucket(depth,tex,shader);
    tp_observed *entry=&now->entries[now->count++];
    tp_pose_links[now->count-1]=0;
    entry->link=now->heads[h];now->heads[h]=(int)now->count;
    now->back[now->count-1]=0;
    if(entry->link)now->back[entry->link-1]=(uint16_t)now->count;
    entry->shader=shader;entry->tex=tex;entry->depth=depth;entry->used=0;
    memcpy(entry->m,m,sizeof(entry->m));
    if(tp_world_match || tp_world_trace){
        if(depth==0x06a59000 && shader==UINT64_C(0xdc80e67f96a16a40) && tex==tp_world_stage(now))
            tp_world_actor[tp_history_index]=tex;
        tp_world_mesh *saved=&tp_world_meshes[tp_history_index][now->count-1];
        if(geometry)*saved=*geometry;
        else memset(saved,0,sizeof(*saved));
    }
    /* The old traversal returned immediately on an exact match, regardless
     * of any best/second distances so far. Check that subset first. Only
     * the first 64 bytes identify a stationary pose in the original. */
    const u32 k=tp_exact_bucket(h,m);
    now->next_exact[now->count-1]=now->exact[k];
    now->exact[k]=(uint16_t)now->count;
    if(now->count==1){
        tp_view.active=tp_view_prepare(now,prev);
        if(!tp_legacy_pose_cpu){
            memcpy(prev->available,prev->exact,sizeof(prev->exact));
            memcpy(prev->next_available,prev->next_exact,prev->count*sizeof(uint16_t));
        }
    }
    if(tp_view.active){
        int ok=tp_view_pose(now,prev,h,out);
        if(tp_view_handled)return ok;
    }
    if(!tp_legacy_pose_cpu){
        uint16_t *link=prev->available+k;
        while(*link){
            unsigned i=*link-1u;
            tp_observed *p=prev->entries+i;
            if(p->used){*link=prev->next_available[i];continue;}
            if(p->shader==shader && p->tex==tex && p->depth==depth && !memcmp(m,p->m,64)){
                *link=prev->next_available[i];
                tp_consume_pose(prev,p,h);
                return 0;
            }
            link=prev->next_available+i;
        }
    }else for(u32 n=prev->exact[k];n;n=prev->next_exact[n-1]){
        tp_observed *p=&prev->entries[n-1];
        if(!p->used && p->shader==shader && p->tex==tex && p->depth==depth &&
           !memcmp(m,p->m,64)){tp_consume_pose(prev,p,h);return 0;}
    }
    /* An exact match is valid even if a projected row has zero length. */
    float den[3];
    if(!tp_distance_scale(m,den)){
        if(tp_fall_trace)tp_pose_links[now->count-1]=-1;
        return 0;
    }
    float best=12.25f, second=1.e9f;
    tp_observed *hit=NULL;
    const int menu=tp_menu_stream(depth,tex,shader)?tp_menu_basis(m):0;
    const int drum=tp_score_drum(now,entry);
    for(int n=prev->heads[h];n;n=prev->entries[n-1].link){
        tp_observed *p=&prev->entries[n-1];
        if(p->shader!=shader || p->tex!=tex || p->depth!=depth)continue;
        if(menu && tp_menu_basis(p->m)!=menu)continue;
        if(drum && !(fabsf(m[19]-p->m[19])<.0001f &&
                     fabsf(m[23]-p->m[23])<.0001f &&
                     fabsf(m[27]-p->m[27])<.0001f))continue;
        float d=tp_scaled_distance(p->m,m,den);
        if(d<best){second=best;best=d;hit=p;}
        else if(d<second && (!hit || memcmp(p->m,hit->m,64)))second=d;
    }
    tp_observed *ordinary=NULL;
    int camera=0,world=0;
    if(tp_camera_match && now->count>3){
        tp_observed *candidate=tp_camera_endpoint(now,prev,tp_pose_links);
        if(!candidate && tp_score_motion && (!hit || best>second*.8f))
            candidate=tp_score_endpoint(now,prev,tp_pose_links);
        if(candidate && (!hit || memcmp(candidate->m,hit->m,64) || best>second*.8f)){
            float d=tp_scaled_distance(candidate->m,m,den);
            float scratch[16];
            if(d<=12.25f*.8f && tp_half_pose(scratch,candidate->m,m)){
                if(hit && best<=second*.8f && tp_half_pose(scratch,hit->m,m))ordinary=hit;
                camera=1;
                hit=candidate;best=d;second=12.25f;
                if(tp_pose_log){
                    unsigned n=++tp_camera_matches;
                    if(!(n&(n-1)))fprintf(stderr,"[tp-camera-match] frame=%u candidates=%u\n",tp_history_frame,n);
                }
            }
        }
    }
    if(tp_world_match && !camera && hit && best>second*.8f){
        tp_observed *resolved=tp_world_endpoint(now,prev,h,den,best);
        if(resolved){
            /* This tie would consume nothing in the ordinary matcher. */
            camera=world=1;
            hit=resolved;best=tp_scaled_distance(hit->m,m,den);second=12.25f;
            if(tp_pose_log){
                unsigned n=++tp_world_matches;
                if(!(n&(n-1)))fprintf(stderr,"[tp-world-match] frame=%u tex=%08x candidates=%u\n",tp_history_frame,tex,n);
            }
        }
    }
    int shared=0;
    if(!hit && (hit=tp_split_endpoint(now,prev))!=NULL){
        best=tp_scaled_distance(hit->m,m,den);
        shared=1;
    }
    if(!hit || best>=12.25f || best>second*.8f || !tp_half_pose(out,hit->m,m)){
        if(tp_fall_trace || tp_world_match)tp_pose_links[now->count-1]=!hit?-2:best>second*.8f?-3:-4;
        return 0;
    }
    tp_pose_links[now->count-1]=(int)(hit-prev->entries)+1;
    if(world)tp_world_claim[hit-prev->entries]=1;
    if(camera){
        /* Preserve the material chain as the untouched matcher would
         * have left it, so other materials do not inherit this choice. */
        if(ordinary)tp_consume_pose(prev,ordinary,h);
    }else if(!shared)tp_consume_pose(prev,hit,h);
    else if(tp_pose_log){
        unsigned n=++tp_shared_poses;
        if(tp_fall_trace || !(n&(n-1)))
            fprintf(stderr,"[tp-pose-split] frame=%u depth=%08x tex=%08x shared=%u\n",
                    tp_history_frame,depth,tex,n);
    }
    for(int i=16;i<48;i++){
        float a=hit->m[i],b=m[i];
        out[i]=(fabsf(a)<100000.f && fabsf(b)<100000.f)?(a+b)*.5f:b;
    }
    if(depth==0x06a59000){
        tp_rigid_lighting(out,hit->m,m,shader);
        tp_moves++;
    }
    if(depth==0x08d39000)tp_zmoves++;
    if(depth==0x07439000 || depth==0x07339000)tp_shadows++;
    return 1;
}
#include "pose_bin.h"
static int tp_pose_with_sweep(u32 depth,u32 tex,u64 shader,const float *m,float *out,const tp_world_mesh *geometry){
    tp_pose_set *now=&tp_history[tp_history_index],*prev=&tp_history[1-tp_history_index];
    unsigned i=now->count;
    int ok=tp_normal_pose(depth,tex,shader,m,out,geometry);
    if(tp_view_handled || !tp_world_match || tp_legacy_sweep || i==now->count || !tp_pose_links[i])return ok;
    tp_observed *p=tp_sweep_candidate(now,prev,tp_pose_links[i]);
    int fragment=0;
    if(!p && !ok && tp_shared_camera && tex==0x0247e100){
        p=tp_bin_endpoint(now,prev);
        if(p && tp_pose_log)fprintf(stderr,"[tp-bin-camera] frame=%u draw=%u prior=%u\n",
            tp_history_frame,i,(unsigned)(p-prev->entries));
    }
    if(!p && !ok && tp_shared_camera && tp_static_fragment){
        p=tp_camera_fragment(now,prev,tp_pose_links[i]);
        fragment=p!=NULL;
    }
    float part[16];
    if(!p || !tp_half_pose(part,p->m,m))return ok;
    if(fragment){
        tp_camera_mid.fragment[p-prev->entries]=1;
        if(tp_pose_log)fprintf(stderr,"[tp-static-fragment] frame=%u depth=%08x tex=%08x\n",
            tp_history_frame,depth,tex);
    }
    memcpy(out,part,64);
    for(int j=16;j<48;j++){
        float a=p->m[j],b=m[j];
        out[j]=(fabsf(a)<100000.f && fabsf(b)<100000.f)?(a+b)*.5f:b;
    }
    if(depth==0x06a59000)tp_rigid_lighting(out,p->m,m,shader);
    tp_pose_links[i]=(int)(p-prev->entries)+1;
    if(!ok){
        if(depth==0x06a59000)tp_moves++;
        if(depth==0x08d39000)tp_zmoves++;
    }
    if(tp_pose_log){
        unsigned n=++tp_sweep_matches;
        if(!(n&(n-1)))fprintf(stderr,"[tp-sweep-match] frame=%u tex=%08x pairs=%u\n",tp_history_frame,tex,n);
    }
    return 1;
}
static int tp_make_pose_mesh(u32 depth,u32 tex,u64 shader,const float *m,float *out,const tp_world_mesh *geometry){
    tp_view_handled=0;
    /* Effects rendered without a depth attachment are only eligible
     * when all 16 values equal the already verified bare world view. */
    if(tp_view.active && !tp_view.stationary && !depth && !tp_identity &&
       !memcmp(m,tp_history[tp_history_index].entries[0].m,64)){
        memcpy(out,tp_view.mid,64);
        memcpy(out+16,m+16,128);
        return tp_view_handled=1;
    }
    int ok=tp_pose_with_sweep(depth,tex,shader,m,out,geometry);
    if(ok && !tp_view_handled && tp_world_match && tp_shared_camera && !tp_legacy_sweep)
        tp_camera_correct_mid(&tp_history[tp_history_index],&tp_history[1-tp_history_index],out);
    return ok;
}
static int tp_make_pose(u32 depth,u32 tex,u64 shader,const float *m,float *out){
    return tp_make_pose_mesh(depth,tex,shader,m,out,NULL);
}
#include "hk_flicker_panel.h"
#include "hk_flicker_pair.h"
#include "hk_flicker_zsync.h"
#include "hk_flicker_zbreak.h"
