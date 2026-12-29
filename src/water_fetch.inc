/* Only the known colour-pass geometry of the player-zero water manager.
 * Pick the two halves together, once per scene, before any attribute
 * unpacking. An unrecognised span takes the unmodified fetch path. */
tp_drop_group=-1;
if(tp_oil_surface_mode)tp_oil_surface_source.binding=NULL;
if (tp_water_trace.drop_clock && packed_payload && g.rsx.current_primitive==1 &&
    dc.n_refs==256 && layout->count==1 && layout->attrs[0]==0 && layout->stride==16) {
    static u32 last_frame;
    if(last_frame!=g_ld_frames) {
        last_frame=g_ld_frames;
        tp_drop_epoch=cellGcm_flip_request_count();
        tp_water_acquire_drops(tp_drop_epoch,&tp_drop_cache);
    }
    rsx_vertex_fetch_attr *p=&dc.fetch_plan.attr[0];
    int idx=tp_drop_index(&tp_drop_cache,p->stable_base);
    if(idx>=0 && p->stable_first==0 && p->stable_last==255 &&
       p->stride==16 && p->elem_size<=16) {
        /* JobOil shares the chain, but has a separate colour program.
         * Only redirect that exact point stream. Leave the depth-only
         * JobWater quad guard, motion history and draw count untouched. */
        const int oil=idx>=TP_DROP_WATER;
        const int matched=!oil || live_legacy_pso_key()==UINT64_C(0xc49f193a7d6d6400);
        if(matched){
            p->stable_base=tp_drop_cache.points[idx];
            tp_drop_group=idx;
        }
        if(oil && (tp_water_trace.mode || tp_draw_check)){
            static u32 oil_groups[2];
            u32 n=++oil_groups[matched];
            if(!(n&(n-1)))fprintf(stderr,"[tp-oil-stream] frame=%u epoch=%u captured=%u "
                "group=%d matched=%d count=%u offset=%08x key=%016llx\n",g_ld_frames,tp_drop_epoch,
                tp_drop_cache.flip,idx,matched,n,p->desc.offset,(unsigned long long)live_legacy_pso_key());
        }
    }
    if(tp_water_trace.mode && (g_ld_frames==1770 || tp_drop_group==0))
        fprintf(stderr,"[tp-water-stream] frame=%u epoch=%u captured=%u group=%d stride=%u first=%u last=%u\n",
                g_ld_frames,tp_drop_epoch,tp_drop_cache.valid?tp_drop_cache.flip:0,
                tp_drop_group,p->stride,p->stable_first,p->stable_last);
}
if (tp_water_trace.snapshot && packed_payload &&
    (dc.n_refs == TP_WATER_TOP_N || dc.n_refs == TP_WATER_FRONT_N) &&
    layout->count == 3 && layout->stride == 48 &&
    layout->attrs[0] == 0 && layout->attrs[1] == 2 && layout->attrs[2] == 3 &&
    live_legacy_pso_key() == UINT64_C(0xb6b42c4846e5cf0e)) {
    static tp_water_snapshot real,oil_real;
    static u32 last_frame, request, accepted[2], declined[2];
    const unsigned part = dc.n_refs == TP_WATER_FRONT_N;
    if (last_frame != g_ld_frames) {
        last_frame = g_ld_frames;
        request = cellGcm_flip_request_count();
        tp_water_acquire(request,&real,tp_oil_surface_mode==1?&oil_real:NULL);
    }
    rsx_vertex_fetch_attr *p = &dc.fetch_plan.attr[0];
    rsx_vertex_fetch_attr *n = &dc.fetch_plan.attr[2];
    rsx_vertex_fetch_attr *c = &dc.fetch_plan.attr[3];
    u32 span = p->stable_last-p->stable_first+1;
    const u8 *copy = NULL;
    if (p->stable_base && span <= 1024 && p->stride == 48 && n->stride == 48 &&
        c->stride == 48 && n->stable_base == p->stable_base+16 &&
        c->stable_base == p->stable_base+32 && n->stable_first == p->stable_first &&
        c->stable_first == p->stable_first && n->stable_last == p->stable_last &&
        c->stable_last == p->stable_last && p->elem_size <= 16 &&
        n->elem_size <= 16 && c->elem_size <= 16) {
        copy = tp_water_stream(&real,part,p->stable_base,span*48);
        if(tp_oil_surface_mode)
            tp_oil_surface_source=tp_oil_tag(&real,g_ld_frames,request,part,
                p->stable_base,copy?copy:p->stable_base,span*48,p->desc.offset);
        if(tp_oil_surface_mode==1 && tp_oil_surface_source.kind==TP_OIL_MESH){
            copy=tp_water_stream(&oil_real,part,p->stable_base,span*48);
            if(copy)tp_oil_surface_source.binding=copy;
            else {
                tp_oil_surface_source.kind=0;
                if(tp_oil_surface_trace && tp_oil_trace_frame(g_ld_frames))
                    fprintf(stderr,"[tp-oil-fail] incoherent capture frame=%u part=%u\n",g_ld_frames,part);
            }
        }
    }
    int water_copy=copy && tp_oil_surface_source.kind!=TP_OIL_MESH;
    unsigned count = water_copy ? ++accepted[part] : ++declined[part];
    if (tp_water_trace.mode && (!(count & (count-1)) || (g_ld_frames>=1440 && g_ld_frames<=3240)))
        fprintf(stderr,"[tp-water-source] frame=%u request=%u part=%s snapshot=%u "
                       "count=%u first=%u span=%u stride=%u same=%d offsets=%d,%d\n",
                g_ld_frames,request,tp_water_part(part),water_copy?real.flip:0,count,
                p->stable_first,span,p->stride,real.valid && real.original[part]==p->stable_base,
                p->stable_base && n->stable_base==p->stable_base+16,
                p->stable_base && c->stable_base==p->stable_base+32);
    if (copy) {
        p->stable_base = copy;
        n->stable_base = copy+16;
        c->stable_base = copy+32;
    }
}
