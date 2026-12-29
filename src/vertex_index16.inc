/* Fused index decode and first-occurrence remap for one 16-bit index
 * array and a single base index. Each draw reserves a fresh numeric
 * interval. Slots outside it are stale. No guest bytes survive the draw. */
static struct {
    int enabled;
    u32 next,slot[65536];
    u64 draws,refs,unique,checked,markers;
} tp_index16;

/* Diagnostic only. The two decoders see one snapshot of the submitted
 * indices even if guest storage changes during validation. */
static int tp_index16_verify(const u8 *raw,u32 count,u32 base,u32 sentinel){
    rsx_vertex_remap ref={0};
    rsx_vertex_ref *rows=(rsx_vertex_ref*)malloc((size_t)count*sizeof(*rows));
    if(!rows)return 0;
    u32 n=0,cuts=0,unique=0;
    int ok=1;
    for(u32 i=0;i<count;i++){
        u32 id=(u32)raw[2*i]*256u+raw[2*i+1];
        if(id==sentinel){
            if(cuts>=dc.n_cuts || dc.cuts[cuts]!=n)ok=0;
            cuts++;
        }else rows[n++]=(rsx_vertex_ref){id,base};
    }
    ok=ok && cuts==dc.n_cuts && n==dc.n_source_refs &&
       rsx_vertex_remap_build(&ref,rows,n,&unique) && unique==dc.n_refs &&
       dc.refs_remapped==(unique<n) &&
       !memcmp(rows,dc.refs,(size_t)unique*sizeof(*rows)) &&
       (!n || !memcmp(ref.occurrence_to_unique,dc.ref_remap.occurrence_to_unique,(size_t)n*sizeof(u32)));
    rsx_vertex_remap_destroy(&ref);
    free(rows);
    return ok;
}

static int tp_index16_run(const rsx_dsp_index_array *ia,u32 base,int restart,u32 marker){
    if(!tp_index16.enabled || !tp_remap.enabled || ia->is_u32 || dc.n_arr || dc.n_refs ||
       !dc.n_idx || dc.n_idx>256 || dc.n_cuts || !dc.refs || !dc.ref_remap.occurrence_to_unique)
        return 0;
    const u8 *sources[256];
    u32 count=0;
    /* Keep the upstream allocation and noncontiguous mapping paths. Validate
     * every batch before modifying the prefix, restart cuts or occurrence map. */
    for(u32 b=0;b<dc.n_idx;b++){
        const u32 n=dc.idx[b].count;
        const u64 start=(u64)ia->offset+(u64)dc.idx[b].first*2;
        if(!n || n>UINT32_MAX/2-count || start+(u64)n*2>0x100000000ull)return 0;
        count+=n;
        if(count>dc.cap_refs || count>dc.ref_remap.occurrence_capacity)return 0;
        sources[b]=guest_ptr(ia->location,(u32)start,n*2);
        if(!sources[b])return 0;
    }
    u8 *raw=NULL;
    if(tp_remap.check){
        raw=(u8*)malloc((size_t)count*2);
        if(!raw)return 0;
        size_t offset=0;
        for(u32 b=0;b<dc.n_idx;b++){
            size_t bytes=(size_t)dc.idx[b].count*2;
            memcpy(raw+offset,sources[b],bytes);
            sources[b]=raw+offset;
            offset+=bytes;
        }
    }
    if(!tp_index16.next || tp_index16.next>UINT32_MAX-count){
        memset(tp_index16.slot,0,sizeof(tp_index16.slot));
        tp_index16.next=1;
    }
    const u32 first=tp_index16.next;
    tp_index16.next+=count;
    const u32 sentinel=restart?marker:UINT32_MAX;
    u32 occurrences=0,unique=0;
    u32 *map=dc.ref_remap.occurrence_to_unique;
    rsx_vertex_ref *refs=dc.refs;
    for(u32 b=0;b<dc.n_idx;b++){
        const u8 *p=sources[b];
        const u32 n=dc.idx[b].count;
        for(u32 i=0;i<n;i++,p+=2){
            const u32 id=((u32)p[0]<<8)|p[1];
            if(id==sentinel){
                if(!rsx_restart_cut_push(&dc.cuts,&dc.n_cuts,&dc.cap_cuts,occurrences)){
                    dc.fetch_ok=0;
                    free(raw);
                    return 1;
                }
                continue;
            }
            u32 slot=tp_index16.slot[id]-first;
            if(slot>=count){
                slot=unique++;
                refs[slot]=(rsx_vertex_ref){id,base};
                tp_index16.slot[id]=first+slot;
            }
            map[occurrences++]=slot;
        }
    }
    dc.n_source_refs=occurrences;
    dc.refs_remapped=unique<occurrences;
    dc.n_refs=unique;
    if(raw){
        int ok=tp_index16_verify(raw,count,base,sentinel);
        free(raw);
        if(!ok){
            fprintf(stderr,"[tp-draw-fail] fused index mismatch count=%u\n",count);
            tp_index16.enabled=0;
            dc.n_cuts=dc.n_refs=dc.n_source_refs=dc.refs_remapped=0;
            return 0;
        }
        tp_index16.checked+=count;
        tp_remap.checked+=occurrences;
    }
    tp_index16.draws++;
    tp_index16.refs+=occurrences;
    tp_index16.unique+=unique;
    tp_index16.markers+=dc.n_cuts;
    tp_remap.draws++;
    tp_remap.refs+=occurrences;
    return 1;
}
