#pragma once
#include <stdint.h>
#include <string.h>

/* The device-failure report consumes the descriptor signature only when
 * printing the recent-draw ring. Keep its exact inputs in serial order with
 * the draw. No heap handles, pointers or mutable RSX state are retained. */
typedef struct {
    uint32_t words[48];
    uint32_t bytes;
} tp_desc_snapshot;
static inline void tp_desc_capture(tp_desc_snapshot *out,const uint32_t *srv,
                                   const uint32_t *smp,const uint32_t *vtex) {
    memcpy(out->words,srv,64);
    memcpy(out->words+16,smp,64);
    if(vtex)memcpy(out->words+32,vtex,64);
    out->bytes=vtex?192u:128u;
}
static inline uint64_t tp_desc_signature(const tp_desc_snapshot *s) {
    const unsigned char *p=(const unsigned char *)s->words;
    uint64_t hash=UINT64_C(1469598103934665603);
    for(uint32_t i=0;i<s->bytes;i++)hash=(hash^p[i])*UINT64_C(1099511628211);
    return hash;
}

/* An immutable sampler ring grows only by appending after a failed
 * first-match search. Cache a proven first index, clear on every recycle,
 * and always recompare all 16 current slots. No GPU addresses are cached. */
typedef struct { uint8_t hint[256]; } tp_desc_samplers;
static inline uint32_t tp_desc_sampler_ref(const uint32_t (*ring)[16],uint32_t n,
                                           const uint32_t *slots) {
    for(uint32_t i=0;i<n;i++)if(!memcmp(ring[i],slots,64))return i;
    return n;
}
static inline uint32_t tp_desc_sampler_find(tp_desc_samplers *cache,
                                           const uint32_t (*ring)[16],uint32_t n,
                                           const uint32_t *slots) {
    /* An empty hint points at entry zero, a common first match. */
    uint32_t h=(37u*slots[0]+11u*slots[1]+3u*slots[2]+slots[3])&255u;
    uint32_t index=cache->hint[h];
    if(index<n && !memcmp(ring[index],slots,64))return index;
    index=tp_desc_sampler_ref(ring,n,slots);
    if(index<n)cache->hint[h]=(uint8_t)index;
    return index;
}
