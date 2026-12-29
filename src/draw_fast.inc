// Exact-byte reuse for the vertex portion of the PSO key. No pointer-only
// hits. Pixel constants, shader state and the render-state key stay live.
static int tp_draw_reference, tp_draw_check;
static unsigned long long tp_vp_hits,tp_vertex_checked,tp_key_checked;
static u64 tp_vertex_key(const u8 *bytes,u32 length) {
    static struct {u32 length; u64 key; u8 bytes[8192];} prev;
    const u64 seed=1469598103934665603ull;
    if(tp_draw_reference || !length || length>sizeof(prev.bytes))return fnv1a(bytes,length,seed);
    if(prev.length==length && !memcmp(prev.bytes,bytes,length)) {
        tp_vp_hits++;
        if(tp_draw_check) {
            u64 expected=fnv1a(bytes,length,seed);
            if(prev.key!=expected){
                fprintf(stderr,"[tp-draw-fail] vertex key\n");
                tp_draw_reference=1;
                return expected;
            }
            tp_key_checked++;
        }
        return prev.key;
    }
    memcpy(prev.bytes,bytes,length);
    prev.length=length;
    prev.key=fnv1a(prev.bytes,length,seed);
    return prev.key;
}
static int tp_original_fetch(const rsx_vertex_fetch_plan* plan,const rsx_vertex_ref* refs,u32 count,u8* out){
    for(u32 i=0;i<count;i++) {
        u8* dst=plan->layout.stride?out+(size_t)i*plan->layout.stride:NULL;
        if(!rsx_vertex_fetch_one(plan,refs+i,dst))return 0;
    }
    return 1;
}
#include "vertex_check.h"
static unsigned tp_draw_changed;
static int tp_fetch_checked(const rsx_vertex_fetch_plan* live,const rsx_vertex_ref* refs,u32 count,u8* out){
    tp_draw_input sample;
    int frozen=tp_draw_input_init(&sample,live);
    const rsx_vertex_fetch_plan *plan=frozen?&sample.plan:live;
    if(!frozen)fprintf(stderr,"[tp-draw-fail] snapshot unavailable count=%u frame=%u\n",count,g_ld_frames);
    int ok=rsx_vertex_fetch_many(plan,refs,count,out);
    size_t bytes=(size_t)count*plan->layout.stride;
    u8 *ref=(u8*)malloc(bytes);
    if(!ref){
        fprintf(stderr,"[tp-draw-fail] comparison allocation\n");
        free(sample.bytes);
        return ok;
    }
    int expected=tp_original_fetch(plan,refs,count,ref);
    u32 vertex=0;
    int changed=frozen?tp_draw_input_changed(&sample,live,refs,count,&vertex):-1;
    if(changed>=0){
        const rsx_vertex_fetch_attr *a=&live->attr[changed];
        unsigned n=++tp_draw_changed;
        if(!(n&(n-1)))fprintf(stderr,"[tp-fetch-source] changes=%u count=%u frame=%u prim=%u "
            "attr=%d vertex=%u offset=%08x stride=%u drop=%d\n",n,count,g_ld_frames,
            g.rsx.current_primitive,changed,vertex,a->desc.offset,a->stride,tp_drop_group);
    }
    if(ok!=expected || (expected && memcmp(out,ref,bytes))){
        size_t first=0;
        if(ok && expected)while(first<bytes && out[first]==ref[first])first++;
        fprintf(stderr,"[tp-draw-fail] fetch count=%u frame=%u prim=%u drop=%d "
                "ok=%d expected=%d frozen=%d changed=%d byte=%zu stride=%u\n",
                count,g_ld_frames,g.rsx.current_primitive,tp_drop_group,ok,expected,
                frozen,changed,first,plan->layout.stride);
        if(expected)memcpy(out,ref,bytes);
        tp_draw_reference=1;
        ok=expected;
    }else if(ok)tp_vertex_checked+=count;
    free(ref);
    free(sample.bytes);
    return ok;
}
static int tp_fetch(const rsx_vertex_fetch_plan* plan,const rsx_vertex_ref* refs,u32 count,u8* out){
    if(tp_draw_reference || !count || !plan->layout.stride)return tp_original_fetch(plan,refs,count,out);
    if(tp_draw_check)return tp_fetch_checked(plan,refs,count,out);
    return rsx_vertex_fetch_many(plan,refs,count,out);
}
