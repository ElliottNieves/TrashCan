#pragma once
/* A phone may expose a different set of vertices as the body turns.
 * The first complete colour, depth and shadow observation establishes
 * shape only. These older world positions must never supply animation
 * endpoints. The transform still comes from the two adjacent frames. */
static int tp_phone_shape_enabled,tp_phone_shape_ready;
static tp_sack_vertex tp_phone_shape_storage[2][TP_SACK_VERTICES];
static tp_sack_draw tp_phone_shape[2];

static void tp_phone_shape_next(const tp_sack_frame *frame,int reset){
    if(!tp_phone_shape_enabled || reset || frame->seen!=0x00aef500){
        tp_phone_shape_ready=0;
        return;
    }
    if(tp_phone_shape_ready || frame->count[0]!=1 || frame->count[1]!=1 ||
       frame->count[2]!=1)return;
    const tp_sack_draw *colour=frame->draw[0],*depth=frame->draw[1],*shadow=frame->draw[2];
    if(colour->count<120 || shadow->count<120 || colour->count!=depth->count ||
       colour->count>TP_SACK_VERTICES || shadow->count>TP_SACK_VERTICES ||
       colour->aliases || depth->aliases || shadow->aliases)return;
    unsigned overlap=0;
    for(unsigned i=0;i<colour->count;i++){
        const tp_sack_vertex *v=colour->vertices+i,*z=depth->vertices+i;
        if(memcmp(v->uv,z->uv,8) || memcmp(v->p,z->p,12))return;
        const tp_sack_vertex *w=tp_sack_find(shadow,v);
        if(!w)continue;
        if(memcmp(v->p,w->p,12))return;
        if(tp_sack_find(colour,v)==v)overlap++;
    }
    if(overlap<64 || overlap*2<colour->count || overlap*2<shadow->count)return;
    for(unsigned i=0;i<2;i++){
        const tp_sack_draw *src=frame->draw[2*i];
        tp_phone_shape[i]=*src;
        tp_phone_shape[i].vertices=tp_phone_shape_storage[i];
        memcpy(tp_phone_shape_storage[i],src->vertices,src->count*sizeof(tp_sack_vertex));
    }
    tp_phone_shape_ready=1;
}

static const tp_sack_vertex *tp_phone_shape_find(const tp_sack_vertex *v){
    const tp_sack_vertex *hit=tp_sack_find(&tp_phone_shape[0],v);
    return hit?hit:tp_sack_find(&tp_phone_shape[1],v);
}
