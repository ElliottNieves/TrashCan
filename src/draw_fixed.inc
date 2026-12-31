// The mapped upload buffers live for one renderer instance, across command
// lists, ring wraps and MSAA resolves. Reacquire all addresses on every init.
typedef struct { D3D12_GPU_VIRTUAL_ADDRESS cb,ps_cb,vb,ib; } tp_draw_buffers;
typedef struct { u32 depth_test,depth_write; } tp_draw_depth;
static struct {
    tp_draw_buffers buffers;
    int enabled;
} tp_fixed;

static tp_draw_buffers tp_live_buffers(void) {
    return (tp_draw_buffers){
        g.cb->lpVtbl->GetGPUVirtualAddress(g.cb),
        g.ps_cb ? g.ps_cb->lpVtbl->GetGPUVirtualAddress(g.ps_cb) : 0,
        g.vb->lpVtbl->GetGPUVirtualAddress(g.vb),
        g.ib->lpVtbl->GetGPUVirtualAddress(g.ib)
    };
}

static void tp_fixed_begin(void) {
    tp_fixed.enabled=!tp_draw_reference && !getenv("TP_LEGACY_DRAW_FIXED");
    if(tp_fixed.enabled)tp_fixed.buffers=tp_live_buffers();
}

static inline tp_draw_buffers tp_fixed_buffers(void) {
    if(tp_fixed.enabled && !tp_draw_check)return tp_fixed.buffers;
    const tp_draw_buffers live=tp_live_buffers();
    if(tp_fixed.enabled && memcmp(&live,&tp_fixed.buffers,sizeof(live))){
        fprintf(stderr,"[tp-draw-fail] upload buffer base frame=%u\n",g_ld_frames);
        tp_fixed.enabled=0;
    }
    return live;
}

static inline tp_draw_depth tp_fixed_depth(tp_draw_depth decoded) {
    if(tp_fixed.enabled && !tp_draw_check)return decoded;
    render_state_t live;
    decode_render_state(&live);
    if(tp_fixed.enabled && (live.depth_test!=decoded.depth_test || live.depth_write!=decoded.depth_write)){
        fprintf(stderr,"[tp-draw-fail] depth flags frame=%u\n",g_ld_frames);
        tp_fixed.enabled=0;
    }
    return (tp_draw_depth){live.depth_test,live.depth_write};
}
