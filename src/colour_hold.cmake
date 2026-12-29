# Both normal draw chunks and FIFO parking use tp_submit_prefix. Install
# one checked hook in this renderer's generated copy before the list closes.
set(tp_gpu_include "${CMAKE_CURRENT_LIST_DIR}/gpu_timing.inc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${tp_gpu_include}")
file(READ "${tp_gpu_include}" tp_gpu_text)
tp_edit("#include \"${tp_gpu_include}\""
        "#include \"${CMAKE_CURRENT_LIST_DIR}/colour_hold.inc\"\n${tp_gpu_text}")
unset(tp_gpu_text)
unset(tp_gpu_include)
tp_edit("static void tp_submit_prefix(void) {"
        "static void tp_submit_prefix(void) {\n    tp_colour_flush();")
tp_edit("static void ld_flush(ld_flush_reason reason)\n{"
        "static void ld_flush(ld_flush_reason reason)\n{\n    tp_colour_flush();")
tp_edit("static void sink_clear(void* user, const rsx_dispatch* r, u32 mask)\n{"
        "static void sink_clear(void* user, const rsx_dispatch* r, u32 mask)\n{\n    tp_colour_flush();")
# Readback, movie and presentation bypass the pose barrier helper.
tp_edit("g.list->lpVtbl->ResourceBarrier(g.list," "tp_colour_raw_barrier(g.list,")
tp_edit("    tp_colour_omitted_calls=0;" "    tp_colour_omitted_calls=0;\n    tp_colour_hold_begin();")

# The implicit depth clear happens immediately before the primary bindings.
# Close the previous read set before its associated second pose can be lost.
tp_edit("    tp_field_import(target);\n    D3D12_RESOURCE_BARRIER bar = {0};" [=[
    tp_field_import(target);
    if (g.depth && !(current_zslot ? g.zdepths[current_zslot-1].cleared : g.depth_cleared))
        tp_colour_flush();
    D3D12_RESOURCE_BARRIER bar = {0};]=])
foreach(direction IN ITEMS begin end)
    if(direction STREQUAL "begin")
        set(tp_from "D3D12_RESOURCE_STATE_RENDER_TARGET")
        set(tp_hold "tp_colour_begin(g.list,target,current_zslot,n_mrt,surf_used,n_surf_used)")
    else()
        set(tp_from "D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE")
        set(tp_hold "tp_colour_end()")
    endif()
    set(tp_branch "    if (tp_batch_colours && tp_pose_on && n_surf_used <= SRV_TABLE_SIZE) {
        if(n_surf_used)tp_emit_colour_barriers(g.list,surf_used,n_surf_used,${tp_from},")
    tp_edit("${tp_branch}" "    if (${tp_hold}) {
        /* These inputs stay readable until the next incompatible operation. */
    } else ${tp_branch}")
endforeach()
unset(tp_from)
unset(tp_branch)
unset(tp_hold)
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_colour_hold.enabled && (tp_pose_log || tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-colour-hold] frame=%u reused=%llu empty=%llu restored=%llu saved_transitions=%llu\n",
                g_ld_frames,tp_colour_hold.reused,tp_colour_hold.empty,tp_colour_hold.restored,tp_colour_hold.saved);
    ld_flush(LD_FLUSH_PRESENT);]=])
