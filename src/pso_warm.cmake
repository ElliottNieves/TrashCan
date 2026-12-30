# Include after packed_depth, shader_timing and the layout edits, before
# resolution.cmake writes tp_video.c. Only the translated VS + PS path opts in.
include("${CMAKE_CURRENT_LIST_DIR}/shader_pair.cmake")
tp_edit("static ID3D12PipelineState* build_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/pso_warm.inc\"\nstatic ID3D12PipelineState* build_pso(")
tp_edit([=[    HRESULT hr = tp_make_pipeline(
        g.dev, &pd, &IID_ID3D12PipelineState, (void**)&pso);]=]
        [=[    HRESULT hr = tp_pso_create(&pd, &pso, rs, vs_hash, ps_hash, vs_length, ps_length);]=])
tp_edit("    tp_prepare_focus();" "    tp_prepare_focus();\n    tp_pso_start();")
tp_edit("    shader_blob_cache_release(&g.vs_blobs);"
        "    tp_pso_stop();\n    shader_blob_cache_release(&g.vs_blobs);")
