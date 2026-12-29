#pragma once
/* The first layer is water. In 0x143770 the other (oil) layer's leading
 * height and alpha are read from +0x1bb980 and written to +0x201130.
 * Its lower front rim starts 51 vertices before the upper rim and takes
 * its height from the water mesh. The 867/102 layout and shader are
 * shared, so neither the shader nor the alternating texture is an ID. */
#include "water_snapshot.h"
#include "water_motion.h"
#include <stdio.h>

enum {
    TP_OIL_GRID_OFFSET = 0x1c0000 - 18048,
    TP_OIL_FACE_OFFSET = 0x201130 - 51*48,
    TP_OIL_WATER = 1,
    TP_OIL_MESH = 2
};
typedef struct {
    const uint8_t *binding;
    unsigned frame, request, captured, part, kind, offset, delta;
} tp_oil_surface_tag;

/* Supply only metadata. The actual vertex fetch and all original
 * bindings continue using the same bytes with the diagnostic enabled. */
static inline tp_oil_surface_tag tp_oil_tag(const tp_water_snapshot *s, unsigned frame,
        unsigned request, unsigned part, const uint8_t *input, const uint8_t *binding,
        unsigned span, unsigned offset) {
    tp_oil_surface_tag t={binding,frame,request,0,part,0,offset,UINT32_MAX};
    if(!request || part>1 || !input || !binding || s->valid!=1 ||
       s->flip!=request-1 || !s->original[part])return t;
    t.captured=s->flip;
    uintptr_t delta=(uintptr_t)input-(uintptr_t)s->original[part];
    if(delta<0x100000u)t.delta=(unsigned)delta;
    unsigned expected=part?TP_OIL_FACE_OFFSET-TP_WATER_FACE_OFFSET:
                           TP_OIL_GRID_OFFSET-TP_WATER_GRID_OFFSET;
    if(span!=(part?TP_WATER_FACE_BYTES:TP_WATER_GRID_BYTES))return t;
    if(!delta)t.kind=TP_OIL_WATER;
    if(delta==expected && binding==input)t.kind=TP_OIL_MESH;
    return t;
}

/* Trace contiguous real mesh uploads in the impact and mixed-layer
 * windows, including the camera and whether the twin still uses the
 * original VB/CB. The stream has no host addresses. */
static inline int tp_oil_trace_frame(unsigned f) {
    return (f>=1735 && f<=1800) || (f>=1840 && f<=1875) ||
           (f>=2200 && f<=2260);
}
static inline void tp_oil_dump(unsigned display,const tp_oil_surface_tag *t,const void *src,
        const float *m,unsigned n,unsigned indices,unsigned mat,unsigned packet,
        unsigned same_vb,unsigned same_cb) {
    static unsigned counts[2];
    if(!tp_oil_trace_frame(t->frame))return;
    const uint32_t h[16]={0x4c494f54u,t->frame,t->request,t->captured,t->part,
        t->kind,n,indices,mat,t->offset,t->delta,packet,same_vb,same_cb,0,0};
    FILE *f=fopen(display?"oil-pose.bin":"oil-surface.bin",counts[display]?"ab":"wb");
    int ok=f && fwrite(h,sizeof(h),1,f)==1 && fwrite(m,64,1,f)==1 &&
        fwrite(src,sizeof(tp_water_vertex),n,f)==n;
    if(f && fclose(f))ok=0;
    if(!ok)fprintf(stderr,"[tp-oil-fail] fixture frame=%u\n",t->frame);
    else {
        unsigned count=++counts[display];
        if(!(count&(count-1)))fprintf(stderr,
            "[tp-oil-surface] frame=%u records=%u kind=%u delta=%x vertices=%u vb=%u cb=%u display=%u\n",
            t->frame,count,t->kind,t->delta,n,same_vb,same_cb,display);
    }
}
