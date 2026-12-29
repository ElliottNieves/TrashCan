# NPUA80247 creates service chains on every stage transition. Upstream's
# running bit is a dispatch token, released *before* the thread's final
# registry access. Only recycle a slot after the last walker returns.
function(tp_chain_edit before after)
    string(FIND "${spurs_src}" "${before}" first)
    string(FIND "${spurs_src}" "${before}" last REVERSE)
    if(first LESS 0 OR NOT first EQUAL last)
        message(FATAL_ERROR "Review SPURS lifetime hook: ${before}")
    endif()
    string(REPLACE "${before}" "${after}" changed "${spurs_src}")
    set(spurs_src "${changed}" PARENT_SCOPE)
endfunction()

tp_chain_edit("} s_jobchains[MAX_JOBCHAINS];" [=[    volatile LONG tp_walkers;
    volatile LONG tp_closing;
} s_jobchains[MAX_JOBCHAINS];]=])
# Re-registration must select the matching handle even with holes below it.
tp_chain_edit([=[    for (int i = 0; i < MAX_JOBCHAINS; i++) {
        if (!s_jobchains[i].jc_ea || s_jobchains[i].jc_ea == jc_ea) {]=]
[=[    for (int empty=0;empty<=1;++empty) for (int i=0;i<MAX_JOBCHAINS;++i) {
        if (s_jobchains[i].jc_ea == (empty ? 0u : jc_ea)) {]=])
tp_chain_edit("        if (idle > 4096) break;" [=[        if (s_jobchains[slot].tp_closing) return;
        if (idle > 4096) break;]=])
tp_chain_edit("            HANDLE th = CreateThread(NULL, 1u << 20, jc_thread," [=[            InterlockedIncrement(&s_jobchains[i].tp_walkers);
            HANDLE th = CreateThread(NULL, 1u << 20, jc_thread,]=])
tp_chain_edit("            else s_jobchains[i].running = 0;" [=[            else {
                s_jobchains[i].running=0;
                InterlockedDecrement(&s_jobchains[i].tp_walkers);
            }]=])
tp_chain_edit("    jc_signal_done(s_jobchains[slot].jc_ea, -1);" [=[    tp_team_stop(&tp_main_team);
    jc_signal_done(s_jobchains[slot].jc_ea, -1);
    InterlockedDecrement(&s_jobchains[slot].tp_walkers);]=])
tp_chain_edit("            s_jobchains[i].running = 0;   /* stop the walker; Join can now succeed */" [=[            InterlockedExchange(&s_jobchains[i].tp_closing,1);
            tp_guard_shutdown((u32)jc_ea);]=])
tp_chain_edit("        while (s_jobchains[i].running) {" [=[        while (s_jobchains[i].running || s_jobchains[i].tp_walkers) {]=])
tp_chain_edit("        /* Joined: the chain is finished, and a later Run starts it at its" [=[        if(s_jobchains[i].tp_closing){
            tp_guard_join((u32)jc_ea);
            memset(&s_jobchains[i],0,sizeof(s_jobchains[i]));
            break;
        }
        /* Joined: the chain is finished, and a later Run starts it at its]=])
