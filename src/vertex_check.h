/* Offline / TP_DRAW_CHECK only. A stable mapping is a range guarantee,
 * not a promise that the guest will leave those bytes alone between two
 * decodes. Copy the bytes that the fetch plan actually mapped (including
 * a water latch if present). Keep the original offsets, sizes, strides,
 * frequency rules, resolver and pointer alignment for independent decoders. */
#ifndef TP_VERTEX_CHECK_H
#define TP_VERTEX_CHECK_H
typedef struct tp_draw_input {
    rsx_vertex_fetch_plan plan;
    size_t span[RSX_DSP_NUM_VERTEX_ATTR];
    u8 *bytes;
} tp_draw_input;

static int tp_draw_input_init(tp_draw_input *sample,const rsx_vertex_fetch_plan *src){
    size_t used=0;
    sample->plan=*src;
    sample->bytes=NULL;
    for(u32 slot=0;slot<src->layout.count;slot++){
        u32 a=src->layout.attrs[slot];
        const rsx_vertex_fetch_attr *f=&src->attr[a];
        sample->span[a]=0;
        if(!f->stable_base)continue;
        if(!f->elem_size || f->stable_last<f->stable_first)return 0;
        /* The last element need not have any trailing padding. */
        u64 bytes=(u64)(f->stable_last-f->stable_first)*f->stride+f->elem_size;
        if(bytes>16u*1024u*1024u || used+bytes>16u*1024u*1024u)return 0;
        sample->span[a]=(size_t)bytes;
        used+=(size_t)bytes+15;
    }
    if(!used)return 1;
    sample->bytes=(u8*)malloc(used);
    if(!sample->bytes)return 0;
    u8 *dst=sample->bytes;
    for(u32 slot=0;slot<src->layout.count;slot++){
        u32 a=src->layout.attrs[slot];
        const u8 *origin=src->attr[a].stable_base;
        if(!sample->span[a])continue;
        dst+=((uintptr_t)origin-(uintptr_t)dst)&15u;
        memcpy(dst,origin,sample->span[a]);
        sample->plan.attr[a].stable_base=dst;
        dst+=sample->span[a];
    }
    return 1;
}

/* Check only the attribute elements used by the draw. Gaps in a sparse
 * stream and unrelated interleaved attributes can legitimately change. */
static int tp_draw_input_changed(const tp_draw_input *sample,const rsx_vertex_fetch_plan *src,
                                 const rsx_vertex_ref *refs,u32 count,u32 *vertex){
    for(u32 slot=0;slot<src->layout.count;slot++){
        const u32 a=src->layout.attrs[slot];
        const rsx_vertex_fetch_attr *f=&src->attr[a];
        const u8 *copy=sample->plan.attr[a].stable_base;
        if(!sample->span[a] || !memcmp(copy,f->stable_base,sample->span[a]))continue;
        for(u32 i=0;i<count;i++){
            u32 e=rsx_vertex_element_index(refs[i].vertex_id,refs[i].base_index,
                                f->desc.frequency,(src->divider_mask>>a)&1u);
            if(e<f->stable_first || e>f->stable_last)continue;
            size_t off=(size_t)(e-f->stable_first)*f->stride;
            if(memcmp(copy+off,f->stable_base+off,f->elem_size)){
                *vertex=i;
                return (int)a;
            }
        }
    }
    return -1;
}
#endif
