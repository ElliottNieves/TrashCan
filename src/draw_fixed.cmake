# Apply last, after all get_pso hooks. A rejected draw never consumes the
# depth flags. Every successful path, including the last-slot hit, has decoded
# them from this draw's live state before returning a pipeline.
tp_edit("static ID3D12PipelineState* get_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/draw_fixed.inc\"\nstatic ID3D12PipelineState* get_pso(tp_draw_depth *tp_depth_out,")
tp_edit("    ID3D12PipelineState* pso = get_pso(" [=[    tp_draw_depth tp_depth={0};
    ID3D12PipelineState* pso = get_pso(&tp_depth,]=])
tp_edit("    decode_render_state(&rs);\n    if (rsx_fp_collect_constants(" [=[    decode_render_state(&rs);
    *tp_depth_out=(tp_draw_depth){rs.depth_test,rs.depth_write};
    if (rsx_fp_collect_constants(]=])
tp_edit("        render_state_t depth_state;\n        decode_render_state(&depth_state);"
        "        const tp_draw_depth depth_state=tp_fixed_depth(tp_depth);")

# Ring offsets, list state and bindings still advance as usual. The primary
# draw and all of its pose packets can share the same four buffer bases.
tp_edit("    tp_keys_begin();" "    tp_keys_begin();\n    tp_fixed_begin();")
tp_edit("    tp_cb_upload(cbdst,pso,xf,NULL);" [=[    tp_cb_upload(cbdst,pso,xf,NULL);
    const tp_draw_buffers tp_bases=tp_fixed_buffers();]=])
foreach(buffer IN ITEMS cb ps_cb vb ib)
    tp_edit("g.${buffer}->lpVtbl->GetGPUVirtualAddress(g.${buffer})" "tp_bases.${buffer}")
endforeach()
