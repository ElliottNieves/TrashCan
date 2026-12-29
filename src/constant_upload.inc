#include "constant_plan.h"
_Static_assert(RSX_DSP_NUM_CONSTANTS==512,"Review VP constant layout");
static struct {
    int enabled;
    tp_constant_plan plans[MAX_PSOS];
    u32 slot;
    u64 copies, sparse, bytes, verified;
} tp_cb;

static void tp_cb_begin(void) {
    memset(&tp_cb,0,sizeof(tp_cb));
    tp_cb.enabled=!getenv("TP_FULL_CONSTANTS") && !tp_draw_reference;
    if(tp_cb.enabled)fprintf(stderr,"[tp-cb] sparse constant uploads active\n");
}

static void tp_cb_build(u32 slot,const u8 *program,u32 count,const char *hlsl) {
    tp_cb.slot=slot;
    if(tp_cb.enabled)
        tp_cb.plans[slot]=tp_constant_ranges(program,count,hlsl);
}

static __declspec(noinline) void tp_check_cb(const tp_constant_plan *plan,u8 *dst,const float *xf,const float *pose){
        // Compare only initialized, shader-visible bytes. Reading a mapped
        // upload buffer is expensive and is restricted to validation runs.
        u8 ref[8192+32];
        memcpy(ref,g.rsx.constants,8192);
        if(pose)memcpy(ref+4096,pose,192);
        memcpy(ref+8192,xf,32);
        int equal=!memcmp(ref+8192,dst+8192,32) && (!pose || !memcmp(ref+4096,dst+4096,192));
        for(u32 i=0;i<plan->count && equal;i++){
            tp_copy_range r=plan->range[i];
            equal=!memcmp(ref+r.first,dst+r.first,r.bytes);
        }
        if(!equal){
            fprintf(stderr,"[tp-draw-fail] constant upload at frame=%u slot=%u\n",g_ld_frames,tp_cb.slot);
            tp_cb.enabled=0;
            memcpy(dst,ref,sizeof(ref));
        }else tp_cb.verified++;
    }

static void tp_cb_upload(u8 *dst, ID3D12PipelineState *pso,const float *xf,const float *pose) {
    const tp_constant_plan *plan=&tp_cb.plans[tp_cb.slot];
    int sparse=tp_cb.enabled && tp_cb.slot<g.n_psos &&
               g.psos[tp_cb.slot].pso==pso && plan->count && plan->bytes<8192;
    if(sparse)tp_apply_constants(plan,dst,g.rsx.constants);
    else memcpy(dst,g.rsx.constants,8192);
    // The display pose override and transform are always written, even
    // when the normal program's range list is empty.
    if(pose)memcpy(dst+4096,pose,192);
    memcpy(dst+8192,xf,32);
    if(!tp_cb.enabled)return;
    tp_cb.copies++;
    tp_cb.bytes+=sparse?plan->bytes:8192u;
    if(sparse)tp_cb.sparse++;
    if(sparse && tp_draw_check && (tp_cb.sparse<=16 || (tp_cb.sparse&255u)==0))tp_check_cb(plan,dst,xf,pose);
}
