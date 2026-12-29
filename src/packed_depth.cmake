# Preserve ps3recomp's standard depth snapshots. The game also reads Z24
# through colour descriptors. Give these a separate pair of CPU descriptors.
tp_edit("#define SRV_CPU_HEAP_SLOTS (SRV_SURF_WIN_BASE + MAX_SURFACES * LD_SWIN_PER)" [=[
#define TP_ZSRV (SRV_SURF_WIN_BASE + MAX_SURFACES * LD_SWIN_PER)
#define TP_ZUAV (TP_ZSRV + MAX_SURFACES)
#define SRV_CPU_HEAP_SLOTS (TP_ZUAV + MAX_SURFACES)
]=])
tp_edit("} zdepth_t;" [=[} zdepth_t;
static zdepth_t tp_zviews[MAX_SURFACES];
static ID3D12PipelineState* tp_alias_pso;
]=])
tp_edit("u32 zindex, D3D12_GPU_DESCRIPTOR_HANDLE* out_source," "u32 zindex, int packed, D3D12_GPU_DESCRIPTOR_HANDLE* out_source,")
tp_edit("srv_cpu(UAV_ZDEPTH_BASE + zindex)" "srv_cpu((packed ? TP_ZUAV : UAV_ZDEPTH_BASE) + zindex)")
tp_edit([=[static int zdepth_snapshot(u32 slot)
{
    if (!slot) return 0;
    zdepth_t* z = &g.zdepths[slot - 1];]=] [=[static int tp_resolve_depth(u32 slot,zdepth_t* z,int packed)
{
    if (!slot) return 0;]=])
tp_edit("slot - 1u, &source_table, &destination_table" "slot - 1u, packed, &source_table, &destination_table")
tp_edit("SetPipelineState(g.list, g.depth_snapshot_pso)" "SetPipelineState(g.list, packed ? tp_alias_pso : g.depth_snapshot_pso)")
tp_edit("    z->snapshot_valid = 1;\n    z->had_write = 0;\n    return 1;\n}" "    z->snapshot_valid = 1;\n    z->had_write = 0;\n    return 1;\n}\nstatic int zdepth_snapshot(u32 slot){return slot && tp_resolve_depth(slot,&g.zdepths[slot-1],0);}\n#include \"${CMAKE_CURRENT_LIST_DIR}/packed_depth.inc\"")
tp_edit("make_depth_snapshot_pipeline() != 0)" "make_depth_snapshot_pipeline() != 0 || tp_build_depth_alias() != 0)")
tp_edit("    if (g.depth_snapshot_pso)\n" "    tp_release_aliases();\n    if (g.depth_snapshot_pso)\n")
tp_edit("        int sampled = -1;\n        /* An address can be both" [=[        int sampled = -1;
        int tp_alias=tp_alias_view(&t,current_zslot,self_zeta_read);
        if(tp_alias>=0){slots[u]=(u32)tp_alias;g_ld_zdepth_srv_binds++;continue;}
        /* An address can be both]=])
tp_edit("            z->had_write = 1;\n    }\n    g_ld_stats.groups_executed++;" "            z->had_write = 1;\n        if(depth_state.depth_test && depth_state.depth_write)tp_zviews[current_zslot-1].snapshot_valid=0;\n    }\n    g_ld_stats.groups_executed++;")
tp_edit("g.zdepths[zslot - 1].snapshot_valid = 0;" "g.zdepths[zslot - 1].snapshot_valid = 0;\n                tp_zviews[zslot-1].snapshot_valid=0;")
tp_edit("    z->w = want_w;" "    tp_zviews[slot].snapshot_valid=0;\n    z->w = want_w;")

# Keep the optional blur confined to the captured full-screen colour passes.
# The shader cache is shared by both display poses. A separate structural key
# prevents a replacement from leaking into a draw with the same RSX program.
tp_edit("static ID3D12PipelineState* get_pso(\n    const rsx_vertex_layout_plan* masked_layout, int packed_payload)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/smooth_focus.inc\"\nstatic ID3D12PipelineState* get_pso(\n    const rsx_vertex_layout_plan* masked_layout, int packed_payload, u32 tp_count)")
tp_edit("    tp_prepare_shaders();" "    tp_prepare_shaders();\n    tp_prepare_focus();")
tp_edit("        ld_vertex_compact_payload());\n    if(tp_gpu.enabled)tp_draw_part(2);"
        "        ld_vertex_compact_payload(), n_tri);\n    if(tp_gpu.enabled)tp_draw_part(2);")
tp_edit("    g_ld_current_pso.valid = 1;" [=[    const u32 tp_pass = tp_focus_pass(tp_count);
    if (tp_pass) {
        const u32 tag = 0x464f4300u | tp_pass;
        key = fnv1a(&tag, sizeof(tag), key);
    }
    g_ld_current_pso.valid = 1;]=])
tp_edit("            vs_hlsl, ps_hlsl, &rs, masked_layout, packed_payload);"
        "            vs_hlsl, tp_focus_program(tp_pass, ps_hlsl), &rs, masked_layout, packed_payload);")
tp_edit("    u32 slots[SRV_TABLE_SIZE], smp_slots[SMP_TABLE_SIZE];"
        "    const int tp_focus_mix = tp_is_focus_mix(&sf, n_tri);\n    u32 slots[SRV_TABLE_SIZE], smp_slots[SMP_TABLE_SIZE];")
tp_edit("        smp_slots[u] = sampler_slot(&t, sampler_key(&t));" [=[        if (tp_focus_mix && (u == 1 || u == 3))
            t.filter = (t.filter & ~0x07070000u) | 0x02020000u;
        smp_slots[u] = sampler_slot(&t, sampler_key(&t));]=])
