/* The renderer's compact path already decoded restart cuts and guest indices.
 * Build exactly the same first-use prefix and occurrence map as ps3recomp.
 * For one base and one 16-bit ID page, the low 16 bits uniquely identify a
 * reference. A candidate is only valid when this draw's prefix proves it.
 * No published guest buffer or reference survives in the scratch table. */
static struct {
    int enabled, check;
    u64 draws, refs, fallback, checked;
    u16 candidates[65536];
} tp_remap;

static int tp_remap_page(const rsx_vertex_ref *refs,u32 count) {
    const u32 base=refs[0].base_index, id=refs[0].vertex_id;
    u32 different=0;
    for(u32 i=1;i<count;i++)
        different|=(refs[i].base_index^base) | ((refs[i].vertex_id^id)>>16);
    return !different;
}

static u32 tp_pack_refs(rsx_vertex_ref *refs,u32 *out,u32 count) {
    u32 unique=0;
    for(u32 i=0;i<count;i++){
        const rsx_vertex_ref ref=refs[i];
        const u16 key=(u16)ref.vertex_id;
        u32 slot=tp_remap.candidates[key];
        if(slot>=unique || refs[slot].vertex_id!=ref.vertex_id){
            /* At most 65,536 unique IDs, even for a longer index stream. */
            slot=unique++;
            refs[slot]=ref;
            tp_remap.candidates[key]=(u16)slot;
        }
        out[i]=slot;
    }
    return unique;
}

static int tp_remap_build(rsx_vertex_remap *map,rsx_vertex_ref *refs,u32 count,u32 *n) {
    /* Upstream owns all allocations and the general 64-bit pair mapping.
       On a capacity increase it both allocates and handles this draw. */
    if(!tp_remap.enabled || !count || count>map->occurrence_capacity ||
       !tp_remap_page(refs,count)){
        if(tp_remap.enabled)tp_remap.fallback++;
        return rsx_vertex_remap_build(map,refs,count,n);
    }
    if(tp_remap.check){
        const size_t bytes=(size_t)count*sizeof(*refs);
        rsx_vertex_ref *copy=(rsx_vertex_ref*)malloc(bytes);
        rsx_vertex_remap reference={0};
        u32 expected=0;
        if(copy)memcpy(copy,refs,bytes);
        if(!copy || !rsx_vertex_remap_build(&reference,copy,count,&expected)){
            fprintf(stderr,"[tp-draw-fail] remap comparison allocation\n");
            tp_remap.enabled=0;
            rsx_vertex_remap_destroy(&reference);
            free(copy);
            return rsx_vertex_remap_build(map,refs,count,n);
        }
        *n=tp_pack_refs(refs,map->occurrence_to_unique,count);
        const size_t indices=(size_t)count*sizeof(u32);
        if(*n!=expected || memcmp(copy,refs,bytes) ||
           memcmp(reference.occurrence_to_unique,map->occurrence_to_unique,indices)){
            fprintf(stderr,"[tp-draw-fail] remap mismatch count=%u\n",count);
            tp_remap.enabled=0;
            memcpy(refs,copy,bytes);
            memcpy(map->occurrence_to_unique,reference.occurrence_to_unique,indices);
            *n=expected;
        }else tp_remap.checked+=count;
        free(copy);
        rsx_vertex_remap_destroy(&reference);
    }else *n=tp_pack_refs(refs,map->occurrence_to_unique,count);
    tp_remap.draws++;
    tp_remap.refs+=count;
    return 1;
}

/* Triangle order in the compact index buffer is already the occurrence
 * order. Strip, fan and quad expansion keep their existing winding logic. */
static int tp_copy_triangles(const rsx_vertex_remap *map,u32 count,u32 *indices) {
    if(!tp_remap.enabled || count>map->occurrence_capacity)return 0;
    memcpy(indices,map->occurrence_to_unique,(size_t)count*sizeof(u32));
    return 1;
}
