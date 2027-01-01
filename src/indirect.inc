// Tracing, explicit targets, PRXs and recovery calls all stay in the
// upstream dispatcher. Guest register state and the per-thread virtual call
// stack must remain visible during the callback and every tail call.
static void tp_dispatch_full(ppu_context*);
static bool tp_trace_indirect(){
    return getenv("PPU_CSCHECK") || getenv("PS3_ICALL_GATE") || getenv("BCTRL_RING") ||
           getenv("PS3_BREADCRUMB") || getenv("PPU_TOCWATCH") || getenv("PS3_CALLTRACE") ||
           getenv("PS3_CALLTRACE_LR") || getenv("PS3_CALLTRACE_TO") || getenv("PS3_CALLTRACE_FROM") ||
           getenv("PS3_CALLTRACE_R5") || getenv("TP_REFERENCE_ICALL") ||
           getenv("FLOW_FORCE_RTCFG") || getenv("PPU_TOCFIX") || getenv("PPU_RETWATCH");
}
extern "C" void ps3_indirect_call(ppu_context* ctx)
{
    static const bool tracing=tp_trace_indirect();
    const uint32_t addr=uint32_t(ctx->ctr);
    if(tracing || g_icall_target_set || !addr || addr>=0x10000000u || g_dispatch_depth>4000)
        return tp_dispatch_full(ctx);
    g_active_ctx=ctx;
    const auto fn=ppu_lookup_icall(addr);
    if(!fn)return tp_dispatch_full(ctx);
    ++g_dispatch_depth;
    if(g_vcall_sp<128)g_vcall_stk[g_vcall_sp]=addr;
    ++g_vcall_sp;
    fn(ctx);
    while(auto tail=g_trampoline_fn){
        g_trampoline_fn=nullptr;
        tail(ctx);
    }
    if(g_vcall_sp>0)--g_vcall_sp;
    --g_dispatch_depth;
}
