# Only a vertex miss in both caches starts a pair. Keep the upstream compiler
# and diagnostics intact as the fallback, including its serial profile counters.
tp_edit("static ID3D12PipelineState* build_pso("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/shader_pair.inc\"\nstatic ID3D12PipelineState* build_pso(")
tp_edit([=[            vs_hr = D3DCompile(
                vs_hlsl, vs_length, "xvs", NULL, NULL, "main",
                "vs_5_0", 0, 0, &vs, &err);]=]
        [=[#if !defined(YZ_PERF_PROFILE)
            if (!tp_shader_pair(vs_hlsl, vs_length, ps_hlsl, ps_length, ps_hash, &vs, &ps))
#endif
                vs_hr = D3DCompile(
                    vs_hlsl, vs_length, "xvs", NULL, NULL, "main",
                    "vs_5_0", 0, 0, &vs, &err);]=])
tp_edit("    ps = shader_blob_cache_find(\n        &g.ps_blobs, ps_hlsl,"
        "    if (!ps) ps = shader_blob_cache_find(\n        &g.ps_blobs, ps_hlsl,")
