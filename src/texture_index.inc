/* Render thread only. Index CPU descriptor addresses, never GPU descriptors,
 * resources, hashes or lookup results. Slot numbers are stored plus one so
 * a zero link is empty. Descending insertion preserves ascending first match.
 */
enum { TP_ADDRESS_BUCKETS=2048 };
_Static_assert(MAX_TEXTURES<=65535,"address links require 16-bit texture slots");
static struct {
    u16 heads[TP_ADDRESS_BUCKETS], next[MAX_TEXTURES];
    u32 count;
    int enabled,check;
    u64 lookups,candidates,checked,rebuilds,gates;
} tp_tex_index;

/* rsx_dispatch.c::rsx_dsp_get_texture decodes these two words without
 * side effects. Read them live on each call. Units that pass still go
 * through the normal decoder, including normalization and depth aliasing. */
enum { TP_TEX_ENABLED, TP_TEX_CUBE, TP_TEX_UNNORM };
static int tp_tex_needed(const rsx_dispatch *rsx,u32 unit,int kind) {
    if(!tp_tex_index.enabled)return 1;
    const u32 base=0x1a00u+unit*0x20u;
    int wanted=unit<RSX_DSP_NUM_TEXTURES && (rsx_dsp_reg(rsx,base+12)>>31);
    if(wanted && kind!=TP_TEX_ENABLED){
        const u32 fmt=rsx_dsp_reg(rsx,base+4);
        wanted=(fmt & (kind==TP_TEX_CUBE ? 4u : (TEX_FMT_UNNORM<<8)))!=0;
    }
    if(tp_tex_index.check){
        rsx_dsp_texture t;
        rsx_dsp_get_texture(rsx,unit,&t);
        const int actual=t.enabled && (kind==TP_TEX_ENABLED ||
            (kind==TP_TEX_CUBE ? t.cubemap : (t.format&TEX_FMT_UNNORM)));
        if(wanted!=actual){
            fprintf(stderr,"[tp-draw-fail] texture unit=%u gate=%d\n",unit,kind);
            tp_tex_index.enabled=0;
            return 1;
        }
        tp_tex_index.gates++;
    }
    return wanted;
}

static u32 tp_address_bucket(u32 offset) {
    return ((offset>>4)*2654435761u)>>21;
}

static void tp_tex_rebuild(const texcache_t *slots,u32 count) {
    memset(tp_tex_index.heads,0,sizeof(tp_tex_index.heads));
    for(u32 end=count;end;--end){
        const u32 b=tp_address_bucket(slots[end-1].offset);
        tp_tex_index.next[end-1]=tp_tex_index.heads[b];
        tp_tex_index.heads[b]=(u16)end;
    }
    tp_tex_index.count=count;
    tp_tex_index.rebuilds++;
}

static void tp_tex_changed(void) {
    /* Includes appends with a failed decode. Failed eviction attempts leave
       the old slot untouched and do not need invalidation. */
    tp_tex_index.count=UINT32_MAX;
}

static int tp_tex_matches(const texcache_t *e,const rsx_dsp_texture *t) {
    return e->location==t->location && e->offset==t->offset &&
           e->format==t->format && e->width==t->width && e->height==t->height &&
           e->pitch==t->pitch && e->remap==(t->remap&0xffffu) && e->cubemap==t->cubemap;
}

static u32 tp_tex_candidate(const texcache_t *slots,u32 count,const rsx_dsp_texture *t) {
    /* The original loop still validates the candidate. Starting at zero
       restores the complete original linear path. */
    if(!tp_tex_index.enabled)return 0;
    if(tp_tex_index.count!=count)tp_tex_rebuild(slots,count);
    tp_tex_index.lookups++;
    u32 first=count;
    for(u32 id=tp_tex_index.heads[tp_address_bucket(t->offset)];id;id=tp_tex_index.next[id-1]){
        tp_tex_index.candidates++;
        if(tp_tex_matches(&slots[id-1],t)){first=id-1;break;}
    }
    if(tp_tex_index.check){
        u32 slow=0;
        while(slow<count && !tp_tex_matches(&slots[slow],t))++slow;
        if(first!=slow){
            fprintf(stderr,"[tp-draw-fail] texture index offset=%08x expected=%u got=%u\n",
                    t->offset,slow,first);
            tp_tex_index.enabled=0;
            return 0;
        }
        tp_tex_index.checked++;
    }
    return first;
}
