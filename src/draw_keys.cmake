# Install after the other get_pso edits. All pass tags, dynamic constants
# and draw metadata must still be evaluated before the last-slot probe.
tp_edit("static ID3D12PipelineState* get_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/draw_keys.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("    tp_cb_begin();" "    tp_cb_begin();\n    tp_keys_begin();")
tp_edit("        key = rsx_fp_structural_hash(fp_uc, fp_size, key);"
        "        key = tp_fragment_key(fp_uc,fp_size,key);")
tp_edit("        key = ld_hash_structural_render_state(&rs, key);"
        "        key = tp_state_key(&rs,key);")
tp_edit("    for (u32 i = 0; i < g.n_psos; i++) {" [=[
    // The append-only table has one slot per final key, including null PSOs.
    // A hit keeps the slot already selected for constant and MSAA binding.
    // The last material often alternates with a different one. The hint
    // is never authoritative, even in the event of a hash bucket conflict.
    const u32 bucket=(u32)(key^(key>>32))&511;
    const int use_slot=!tp_draw_reference && !tp_keys.disabled;
    u32 last_slot=tp_cb.slot;
    int last_hit=use_slot && last_slot<g.n_psos && g.psos[last_slot].key==key;
    if(use_slot && !last_hit){
        last_slot=tp_keys.hints[bucket]-1;
        last_hit=last_slot<g.n_psos && g.psos[last_slot].key==key;
        if(last_hit && tp_keys.check)++tp_keys.hint_hits;
    }
    if(tp_keys.check)++tp_keys.calls;
    if(last_hit && !tp_keys.check){
#if defined(YZ_PERF_PROFILE)
        g_ld_profile.total.pso_probes++;
        g_ld_profile.total.pso_hits++;
#endif
        tp_cb.slot=last_slot;
        return g.psos[last_slot].pso;
    }
    for (u32 i = 0; i < g.n_psos; i++) {]=])
tp_edit("            tp_cb.slot=i;" [=[
            if(last_hit){
                if(i==last_slot)++tp_keys.slot_hits;
                else{
                    fprintf(stderr,"[tp-draw-fail] PSO slot frame=%u\n",g_ld_frames);
                    tp_keys.disabled=1;
                }
            }
            if(use_slot)tp_keys.hints[bucket]=i+1;
            tp_cb.slot=i;]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[
    if(tp_keys.check && g_ld_frames%120==0)
        fprintf(stderr,"[tp-keys] frame=%u calls=%llu fragment=%llu state=%llu slot=%llu hint=%llu\n",
            g_ld_frames,tp_keys.calls,tp_keys.fragments,tp_keys.states,tp_keys.slot_hits,tp_keys.hint_hits);
    ld_flush(LD_FLUSH_PRESENT);]=])
