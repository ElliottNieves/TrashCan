#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Eligible input is an ordered stream of 16-bit indices, already checked
 * for guest mappings, remap allocation, a single base, and no array draws.
 * Keep the index bytes and two numeric sequences only. Vertex addresses,
 * materials, transforms, poses and guest pointers never enter the cache.
 * Always read the current bytes. No hit across a restart-mode change or
 * on a stream with actual cuts. The original decoder handles all misses. */
enum {
    TP_INDEX_MIN=24, TP_INDEX_SMALL=384, TP_INDEX_MAX=3072,
    TP_INDEX_SMALL_SETS=256, TP_INDEX_LARGE_SETS=64,
    TP_INDEX_SETS=TP_INDEX_SMALL_SETS+TP_INDEX_LARGE_SETS
};
typedef struct { uint32_t count,marker,unique; } tp_index_tag;
typedef struct {
    int enabled;
    uint64_t hits,misses,restored,verified;
    tp_index_tag tags[2*TP_INDEX_SETS];
    uint8_t victim[TP_INDEX_SETS];
    uint16_t short_streams[2*TP_INDEX_SMALL_SETS][3*TP_INDEX_SMALL];
    uint16_t long_streams[2*TP_INDEX_LARGE_SETS][3*TP_INDEX_MAX];
    uint8_t scratch[2*TP_INDEX_MAX];
} tp_index_archive;
static tp_index_archive tp_i16cache;
static inline void tp_index_reset(int enabled){
    /* Invalidating the tags is sufficient. Leave the backing storage
     * untouched, including on startup with reuse disabled. */
    memset(&tp_i16cache,0,offsetof(tp_index_archive,short_streams));
    tp_i16cache.enabled=enabled;
}

static inline uint16_t *tp_index_bytes(uint32_t slot){
    return slot<2*TP_INDEX_SMALL_SETS ? tp_i16cache.short_streams[slot] :
           tp_i16cache.long_streams[slot-2*TP_INDEX_SMALL_SETS];
}
static inline uint32_t tp_index_set(const uint8_t *bytes,uint32_t n){
    uint32_t a,b,c;
    memcpy(&a,bytes,4);
    memcpy(&b,bytes+(n&~1u),4);
    memcpy(&c,bytes+(n-2)*2,4);
    uint32_t h=(n*0x9e3779b9u)^(a*0x27d4eb2du)^(b*0x85ebca6bu)^(c*0xc2b2ae35u);
    return n<=TP_INDEX_SMALL ? h>>24 : TP_INDEX_SMALL_SETS+(h>>26);
}
static inline void tp_index_restore(const uint16_t *packed,uint32_t n,
                                    uint32_t unique,uint32_t base,
                                    rsx_vertex_ref *refs,uint32_t *map){
    const uint16_t *order=packed+n;
    const uint16_t *ids=order+n;
    for(uint32_t i=0;i<unique;i++)refs[i]=(rsx_vertex_ref){ids[i],base};
    for(uint32_t i=0;i<n;i++)map[i]=order[i];
}
static inline int tp_index_lookup(const uint8_t *raw,uint32_t n,uint32_t marker,
                                  uint32_t base,rsx_vertex_ref *refs,uint32_t *map,
                                  uint32_t *unique,uint32_t *save_slot){
    uint32_t set=tp_index_set(raw,n);
    for(uint32_t way=0;way<2;way++){
        uint32_t slot=2*set+way;
        const tp_index_tag *tag=&tp_i16cache.tags[slot];
        if(tag->count!=n || tag->marker!=marker)continue;
        const uint16_t *p=tp_index_bytes(slot);
        if(memcmp(raw,p,2*n))continue;
        *unique=tag->unique;
        tp_index_restore(p,n,*unique,base,refs,map);
        tp_i16cache.victim[set]=(uint8_t)(1-way);
        tp_i16cache.hits++;
        tp_i16cache.restored+=n;
        return 1;
    }
    tp_i16cache.misses++;
    *save_slot=2*set+tp_i16cache.victim[set];
    return 0;
}
static inline void tp_index_save(uint32_t slot,const uint8_t *raw,uint32_t n,
                                 uint32_t marker,const rsx_vertex_ref *refs,
                                 const uint32_t *map,uint32_t unique){
    uint16_t *packed=tp_index_bytes(slot);
    uint16_t *order=packed+n;
    uint16_t *ids=order+n;
    memcpy(packed,raw,n*2);
    /* The map contains only indices < n <= 3072. IDs are 16-bit input. */
    for(uint32_t i=0;i<n;i++)order[i]=(uint16_t)map[i];
    for(uint32_t i=0;i<unique;i++)ids[i]=(uint16_t)refs[i].vertex_id;
    tp_i16cache.tags[slot]=(tp_index_tag){n,marker,unique};
    tp_i16cache.victim[slot/2]=(uint8_t)(1-(slot&1));
}
