// Only the renderer thread owns these entries. A hit proves equality of
// the complete source span, including all levels, padding and cube faces.
// The hash on a miss is calculated on the snapshot itself, so an in-flight
// update can't associate the hash of one read with a different copy.
typedef struct {
    u8 *bytes;
    u32 capacity,length;
    u64 hash;
    const u8 *watched;
    const u8 *busy;
    u32 busy_frame,last_request;
} tp_snapshot;
static tp_snapshot tp_textures[MAX_TEXTURES];
static size_t tp_reserved;
static u32 tp_short_frame,tp_short_need;
static u64 tp_reclaims,tp_recycles,tp_uncached;
static u64 tp_hits,tp_misses,tp_proved,tp_bytes;
static int tp_snapshots,tp_verify_textures;
#include "texture_watch.h"
static void tp_release_textures(void){
    for(unsigned i=0;i<MAX_TEXTURES;i++)free(tp_textures[i].bytes);
    memset(tp_textures,0,sizeof(tp_textures));
    tp_reserved=0;
    tp_short_need=0;
    tp_reclaims=tp_recycles=tp_uncached=0;
}

// A stage or language change can leave most of the snapshot budget in
// inactive slots. Only reclaim CPU storage. GPU descriptors and resources
// have their own lifetime, independent of these verification copies.
static int tp_snapshot_idle(const tp_snapshot *other,const tp_snapshot *current){
    return other!=current && other->capacity &&
        (u32)(g_ld_frames-other->last_request)>=120u &&
        (!other->busy || (u32)(g_ld_frames-other->busy_frame)>=30u);
}
static void tp_forget_copy(tp_snapshot *s){
    tp_reserved-=s->capacity;
    memset(s,0,sizeof *s);
    ++tp_reclaims;
}
static int tp_grow_copy(tp_snapshot *s,u32 span,size_t budget){
    if(span<=s->capacity)return 1;
    if(span>budget || tp_reserved>budget)return 0;
    const size_t grow=span-s->capacity;
    if(grow>budget-tp_reserved){
        const u32 need=(u32)(grow-(budget-tp_reserved));
        if(tp_short_need && (u32)g_ld_frames==tp_short_frame && need>=tp_short_need)return 0;
        // Check availability first. A full working set must not discard
        // valid copies if the new view would still be too big.
        size_t idle=0;
        tp_snapshot *best=NULL;
        for(unsigned i=0;i<MAX_TEXTURES;i++){
            tp_snapshot *other=&tp_textures[i];
            if(!tp_snapshot_idle(other,s))continue;
            idle+=other->capacity;
            if(other->capacity>=span && (!best || other->capacity<best->capacity)){
                best=other;
                if(best->capacity==span)break;
            }
        }
        if(idle<need){
            tp_short_frame=(u32)g_ld_frames;
            tp_short_need=need;
            return 0;
        }
        if(best && best->capacity-span<=span/2){
            // Move just the allocation. Neither the old hash nor the
            // old write-watch state applies to a different texture.
            u8 *bytes=best->bytes;
            const u32 capacity=best->capacity;
            tp_forget_copy(best);
            tp_reserved-=s->capacity;
            free(s->bytes);
            *s=(tp_snapshot){.bytes=bytes,.capacity=capacity,.last_request=(u32)g_ld_frames};
            tp_reserved+=capacity;
            ++tp_recycles;
            return 1;
        }
        for(unsigned i=0;i<MAX_TEXTURES && grow>budget-tp_reserved;i++){
            tp_snapshot *other=&tp_textures[i];
            if(!tp_snapshot_idle(other,s))continue;
            free(other->bytes);
            tp_forget_copy(other);
        }
    }
    u8 *p=(u8*)realloc(s->bytes,span);
    if(!p)return 0;
    tp_reserved+=grow;
    s->capacity=span;
    s->bytes=p;
    return 1;
}
static u64 tp_texture_hash(u32 index,const rsx_dsp_texture *t,int *readable,const u8 **upload){
    *upload=NULL;
    if(!tp_snapshots || index>=MAX_TEXTURES)return texture_content_hash(t,readable);
    tp_snapshot *s=tp_textures+index;
    s->last_request=(u32)g_ld_frames;
    u32 span=texture_source_span(t);
    const u8 *src=span>=4096?guest_ptr(t->location,t->offset,span):NULL;
    if(!src)return texture_content_hash(t,readable);
    if(s->busy){
        if(s->busy==src && g_ld_frames-s->busy_frame<30u)
            return texture_content_hash(t,readable);
        s->busy=NULL;
    }
    const int loading_atlas=t->location==1 && t->offset==0x06725800 &&
        span==1048576 && t->width==512 && t->height==512;
    unsigned attempts=0;
retry:
    ++attempts;
    const int clean=tp_texture_clean(s,src,span,t->location);
    if(s->length==span && (clean || !memcmp(s->bytes,src,span))){
        tp_hits++;
        tp_bytes+=span;
    }else{
        if(s->capacity<span && !tp_grow_copy(s,span,96u<<20)){
            ++tp_uncached;
            return texture_content_hash(t,readable);
        }
        memcpy(s->bytes,src,span);
        s->hash=tp_source_hash(s->bytes,span);
        s->length=span;
        tp_misses++;
        // A guest producer can still be writing a dynamic texture during
        // the first read. Require a matching second read before publishing.
        if(memcmp(s->bytes,src,span)){
            // A producer can still be filling the source after three probes.
            // Drop this tentative copy. Never reuse its hash on the retry.
            s->length=0;
            if(attempts==3)
                fprintf(stderr,"[tp-texture-busy] frame=%u index=%u src=%u:%08x span=%u\n",
                        g_ld_frames,index,t->location,t->offset,span);
            if(attempts<8){
#ifdef _WIN32
                // The 512x512 loading atlas at 06725800 can remain in
                // flight for multiple milliseconds during stage entry.
                // Yield a timeslice only on contention with this producer.
                if(attempts>=3 && loading_atlas)Sleep(1);
                else if(attempts>=3)SwitchToThread();
#endif
                goto retry;
            }
            fprintf(stderr,"[tp-draw-fail] texture unstable at %u frame %u\n",index,g_ld_frames);
            // A busy loading atlas must not permanently switch the entire
            // renderer back to hashing every image. Only this view uses the
            // reference path until it can publish a fresh, verified copy.
            s->watched=NULL;
            s->busy=src;
            s->busy_frame=g_ld_frames;
            return texture_content_hash(t,readable);
        }
    }
    if(tp_verify_textures){
        const u64 reference=texture_content_hash(t,readable);
        if(!*readable || reference!=s->hash){
            /* Keep the comparison strict. Re-hash the renderer-owned copy
             * separately before inspecting the guest's current bytes. */
            const u64 saved=tp_source_hash(s->bytes,span);
            int now_readable=0;
            const u64 now=texture_content_hash(t,&now_readable);
            u32 first=0;
            while(first<span && s->bytes[first]==src[first])first++;
            fprintf(stderr,"[tp-texture-detail] src=%u:0x%08X size=%ux%u span=%u "
                           "snapshot_valid=%d reference_readable=%d latest_readable=%d "
                           "reference_still_current=%d first_difference=%u\n",
                           t->location,t->offset,t->width,t->height,span,
                           saved==s->hash,*readable,now_readable,reference==now,first);
            // Only retry a proven change of the live source. A corrupt
            // cached hash, unreadable data or repeated mismatch still fails.
            if(saved==s->hash && *readable && now_readable && first<span){
                // This loading atlas can change in the middle of both
                // diagnostic hashes. Discard the copy and require a new
                // byte match and a fresh, equal reference hash.
                if(loading_atlas && attempts<8){
                    s->length=0;
#ifdef _WIN32
                    Sleep(1);
#endif
                    goto retry;
                }
                if(now==reference && attempts<3)goto retry;
            }
            fprintf(stderr,"[tp-draw-fail] texture changed during comparison at %u frame %u\n",index,g_ld_frames);
            tp_snapshots=0;
            return reference;
        }
        tp_proved++;
    }
    *readable=1;
    *upload=s->bytes;
    return s->hash;
}
