# Only the two consecutive colour input loops are eligible. All other
# transitions remain exactly as recorded by the pose backend.
tp_edit("    tp_unused_begin();" [=[
    tp_unused_begin();
    tp_batch_colours=tp_pose_on && (!tp_samples || !getenv("TP_LEGACY_MS_DRAWS")) && !tp_draw_reference && !getenv("TP_LEGACY_COLOUR_BARRIERS");
    tp_colour_omitted_calls=0;
]=])
foreach(direction IN ITEMS begin end)
    set(from "D3D12_RESOURCE_STATE_RENDER_TARGET")
    set(to "D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE")
    if(direction STREQUAL "end")
        set(from "D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE")
        set(to "D3D12_RESOURCE_STATE_RENDER_TARGET")
    endif()
    set(loop "    for (u32 k = 0; k < n_surf_used; k++) {
        bar.Transition.pResource = g.surfaces[surf_used[k]].tex;
        bar.Transition.StateBefore = ${from};
        bar.Transition.StateAfter = ${to};
        tp_pose_barrier(g.list, 1, &bar);
    }")
    tp_edit("${loop}" "    if (tp_batch_colours && tp_pose_on && n_surf_used <= SRV_TABLE_SIZE) {
        if(n_surf_used)tp_emit_colour_barriers(g.list,surf_used,n_surf_used,${from},${to});
    } else
${loop}")
endforeach()
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_batch_colours && (tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-colours] frame=%u saved_calls=%llu\n",g_ld_frames,tp_colour_omitted_calls);
    ld_flush(LD_FLUSH_PRESENT);]=])
include("${CMAKE_CURRENT_LIST_DIR}/colour_hold.cmake")
