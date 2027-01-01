# Add D3D12 timestamps to local source copy. Don't insert any extra flushes.
tp_edit("static void ld_flush(ld_flush_reason reason)" "#include \"${CMAKE_CURRENT_LIST_DIR}/chunk_size.h\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/gpu_timing.inc\"\nstatic void ld_flush(ld_flush_reason reason)")
tp_edit("    g.ready = 1;" "    tp_gpu_start();\n    g.ready = 1;")
tp_edit("    const HRESULT close_hr = g.list->lpVtbl->Close(g.list);" "    if(tp_gpu.enabled)tp_gpu_stop_list();\n    const HRESULT close_hr = g.list->lpVtbl->Close(g.list);")
tp_edit("    g.queue->lpVtbl->ExecuteCommandLists(g.queue, 1, lists);" "    LONGLONG tp_submit=tp_gpu.enabled?tp_clock_now():0;\n    g.queue->lpVtbl->ExecuteCommandLists(g.queue, 1, lists);")
tp_edit("    const u64 completed = g.fence->lpVtbl->GetCompletedValue(g.fence);" "    LONGLONG tp_wait=tp_gpu.enabled?tp_clock_now():0;\n    const u64 completed = g.fence->lpVtbl->GetCompletedValue(g.fence);")
tp_edit("    ld_drain_info_queue(\"flush\");" [=[    if(tp_gpu.enabled)tp_gpu_finish(reason,tp_submit,tp_wait);
    tp_chunk_finish(&tp_chunks,reason==LD_FLUSH_GUEST_REFERENCE,reason==LD_FLUSH_PRESENT,
                    tp_list_index,tp_chunk_draws);
    tp_list_index=tp_chunk_draws=0;
    ld_drain_info_queue("flush");]=])
tp_edit("    /* A guest-side failure can occur before the next flip" "    tp_submit_chunk();\n    /* A guest-side failure can occur before the next flip")
tp_edit("    g.list->lpVtbl->Reset(g.list, g.alloc, NULL);" "    g.list->lpVtbl->Reset(g.list, g.alloc, NULL);\n    if(tp_gpu.enabled && reason!=LD_FLUSH_SHUTDOWN)g.list->lpVtbl->EndQuery(g.list,tp_gpu.heap,D3D12_QUERY_TYPE_TIMESTAMP,0);")
tp_edit("    if (g.dev) g.dev->lpVtbl->Release(g.dev);" "    tp_gpu_drop();\n    if (g.dev) g.dev->lpVtbl->Release(g.dev);")
tp_edit("    sink_end_impl(user, r);" "    if(tp_gpu.enabled){tp_gpu.mark=tp_clock_now();tp_gpu.draws++;}\n    sink_end_impl(user, r);\n    if(tp_gpu.enabled)tp_draw_part(5);")
tp_edit("    if (!dc.n_source_refs)" "    if(tp_gpu.enabled)tp_draw_part(0);\n    if (!dc.n_source_refs)")
tp_edit("    ID3D12PipelineState* pso = get_pso(" "    if(tp_gpu.enabled)tp_draw_part(1);\n    ID3D12PipelineState* pso = get_pso(")
tp_edit("        ld_vertex_compact_payload());\n    if (!pso)" "        ld_vertex_compact_payload());\n    if(tp_gpu.enabled)tp_draw_part(2);\n    if (!pso)")
tp_edit("        /* LD_PS1_BUF0=1" "        if(!u && tp_gpu.enabled)tp_draw_part(3);\n        /* LD_PS1_BUF0=1")
tp_edit("    const u32 required_srv_tables = 1u + (vtex_mask != 0);" "    if(tp_gpu.enabled)tp_draw_part(4);\n    const u32 required_srv_tables = 1u + (vtex_mask != 0);")
tp_edit("        const HRESULT present_hr = g.swap->lpVtbl->Present(g.swap, 1, 0);" "        LONGLONG tp_present=tp_gpu.enabled?tp_clock_now():0;\n        const HRESULT present_hr = g.swap->lpVtbl->Present(g.swap, 1, 0);\n        if(tp_gpu.enabled)tp_draw_report(tp_present,tp_clock_now());")
