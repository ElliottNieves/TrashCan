#pragma once
/* Only the renderer thread consumes the arena's write bits. Observe them
 * before comparing, never clear them after copying (a concurrent update
 * would then be lost). Guest I/O, small images and unsupported hosts keep
 * their original byte comparisons. The owned copy remains the upload source. */
extern int tp_guest_write_watch;
static int tp_watch_enabled;
static u64 tp_watch_hits,tp_watch_bytes,tp_watch_dirty;
static int tp_texture_clean(tp_snapshot *s,const u8 *src,u32 span,u32 location){
    const u8 *previous=s->watched;
    s->watched=NULL;
    if(!tp_watch_enabled || location || span<(64u<<10) || span>(32u<<20) ||
       s->length!=span)return 0;
    // Include both partial pages. A reset also consumes writes belonging
    // to any other view of those pages, including adjacent packed images.
    const uintptr_t mask=4095;
    const uintptr_t begin=(uintptr_t)src & ~mask;
    const uintptr_t end=((uintptr_t)src+span+mask) & ~mask;
    static PVOID pages[(32u<<20)/4096+1];
    ULONG_PTR count=sizeof(pages)/sizeof(pages[0]);
    DWORD granularity=0;
    if(GetWriteWatch(WRITE_WATCH_FLAG_RESET,(PVOID)begin,end-begin,
                     pages,&count,&granularity) || granularity!=4096){
        // A failed reset may have consumed writes for other slots too.
        tp_watch_enabled=0;
        fprintf(stderr,"[tp-texture-watch] unavailable, using byte comparisons\n");
        return 0;
    }
    s->watched=src;
    if(count){
        ++tp_watch_dirty;
        for(unsigned i=0;i<MAX_TEXTURES;i++){
            tp_snapshot *other=tp_textures+i;
            const uintptr_t p=(uintptr_t)other->watched;
            if(other!=s && p && p<end && begin<p+other->length)other->watched=NULL;
        }
        return 0;
    }
    if(previous!=src)return 0;
    ++tp_watch_hits;
    tp_watch_bytes+=span;
    return 1;
}
