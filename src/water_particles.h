#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The same chain writes 64 JobWater then 64 JobOil records, each with
 * 256 position vectors from +0x5F0 through +0x15EF. Keep record IDs and
 * endian order. Neither job list nor guest memory is ever written here. */
enum { TP_DROP_WATER=64, TP_DROP_GROUPS=128, TP_DROP_OFFSET=0xc0+0x5f0, TP_DROP_BYTES=256*16,
       TP_DROP_STRIDE=0x2df0, TP_DROP_HISTORY=4 };
typedef struct {
    const uint8_t *base;
    unsigned flip, valid, groups;
    uint8_t points[TP_DROP_GROUPS][TP_DROP_BYTES];
} tp_drop_frame;
static inline void tp_drop_publish(tp_drop_frame *s,unsigned flip,const uint8_t *manager,int oil) {
    if (s->valid && s->flip==flip) {
        s->valid=2;
        return;
    }
    s->base=manager+TP_DROP_OFFSET;
    s->flip=flip;
    s->valid=1;
    s->groups=oil?TP_DROP_GROUPS:TP_DROP_WATER;
    for(unsigned i=0;i<s->groups;++i)
        memcpy(s->points[i],s->base+TP_DROP_STRIDE*i,TP_DROP_BYTES);
}
static inline int tp_drop_copy(tp_drop_frame *dst,const tp_drop_frame *s,unsigned request) {
    if(!request || s->valid!=1 || s->flip!=request-1 ||
       (s->groups!=TP_DROP_WATER && s->groups!=TP_DROP_GROUPS)){
        dst->valid=0;
        return 0;
    }
    /* When oil is off, retain the 64-record transfer on both sides. */
    memcpy(dst,s,offsetof(tp_drop_frame,points)+(size_t)s->groups*TP_DROP_BYTES);
    return 1;
}
static inline int tp_drop_index(const tp_drop_frame *s,const uint8_t *src) {
    if(s->valid!=1 || !src || (s->groups!=TP_DROP_WATER && s->groups!=TP_DROP_GROUPS))return -1;
    uintptr_t delta=(uintptr_t)src-(uintptr_t)s->base;
    if(delta>=s->groups*TP_DROP_STRIDE || delta%TP_DROP_STRIDE)return -1;
    return (int)(delta/TP_DROP_STRIDE);
}
static inline int tp_drop_oil_program(int enabled,int group,uint64_t key,uint32_t colour,uint32_t depth) {
    /* 015739 and 025621 captured opposite sides of the same two-pass
     * depth filter. Require matching colour/depth attachment pairs. */
    return enabled && group>=TP_DROP_WATER && group<TP_DROP_GROUPS &&
           key==UINT64_C(0xc49f193a7d6d6400) &&
           ((colour==0x085b9000 && depth==0x08799000) ||
            (colour==0x08979000 && depth==0x08b59000));
}
