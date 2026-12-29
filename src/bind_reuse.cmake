# Include after pose and descriptor table edits. Invalidate before any non-draw
# pipeline and at every list reset. Prefix submissions reset the list without
# releasing descriptors or resetting the allocator.
tp_edit("static void ld_flush(ld_flush_reason reason)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/bind_reuse.inc\"\nstatic void ld_flush(ld_flush_reason reason)")
tp_edit("    tp_gpu_start();" "    tp_bind_begin(tp_draw_reference);\n    tp_gpu_start();")
tp_edit("    g.list->lpVtbl->Reset(g.list, g.alloc, NULL);"
        "    tp_bind_reset();\n    g.list->lpVtbl->Reset(g.list, g.alloc, NULL);")
tp_edit("    tp_submit_chunk();" [=[    {
        const unsigned before=tp_list_index;
        tp_submit_chunk();
        if(before!=tp_list_index)tp_bind_reset();
    }]=])
tp_edit("    g.list->lpVtbl->SetPipelineState(g.list, packed ? tp_alias_pso"
        "    tp_bind_reset();\n    g.list->lpVtbl->SetPipelineState(g.list, packed ? tp_alias_pso")
tp_edit("    g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL);"
        "    tp_bind_reset();\n    g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL);")
tp_edit([=[    g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps);
    const D3D12_GPU_DESCRIPTOR_HANDLE table = srv_table(slots);]=]
        [=[    if(!tp_bind.valid)g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps);
    const D3D12_GPU_DESCRIPTOR_HANDLE table = srv_table(slots);]=])
tp_edit([=[    g.list->lpVtbl->SetPipelineState(g.list, pso);
    g.list->lpVtbl->SetGraphicsRootSignature(g.list, g.rootsig_x);]=]
        [=[    if(!tp_bind.valid || tp_bind.pso!=pso){
        g.list->lpVtbl->SetPipelineState(g.list,pso);
        tp_bind.pso=pso;
    } else tp_bind.same_pso++;
    if(!tp_bind.valid)g.list->lpVtbl->SetGraphicsRootSignature(g.list,g.rootsig_x);]=])
tp_edit("    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 2, stbl);"
        [=[    if(!tp_bind.valid || tp_bind.sampler.ptr!=stbl.ptr){
        g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,2,stbl);
        tp_bind.sampler=stbl;
    }]=])
tp_edit([=[    g.list->lpVtbl->RSSetViewports(g.list, 1, &dvp);

    g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc);
    /* Dynamic stencil reference (kept out of the PSO key on purpose). */
    g.list->lpVtbl->OMSetStencilRef(
        g.list, rsx_dsp_reg(&g.rsx, M_STENCIL_FUNC_REF) & 0xFFu);]=]
        [=[    tp_bind_raster(&dvp,&sc,rsx_dsp_reg(&g.rsx,M_STENCIL_FUNC_REF)&0xffu);]=])
tp_edit([=[    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    {
        const u64 serial = ++g_ld_recent_draw_total;]=]
        [=[    if(!tp_bind.valid)
        g.list->lpVtbl->IASetPrimitiveTopology(g.list,D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if(tp_bind.enabled){
        tp_bind.draws++;
        if(tp_bind.valid)tp_bind.reused++;
        tp_bind.valid=1;
    }
    {
        const u64 serial = ++g_ld_recent_draw_total;]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_bind.enabled && tp_pose_log && g_ld_frames%120==0)
        fprintf(stderr,"[tp-bind] frame=%u draws=%llu reused=%llu same_pso=%llu\n",
                g_ld_frames,tp_bind.draws,tp_bind.reused,tp_bind.same_pso);
    ld_flush(LD_FLUSH_PRESENT);]=])
include("${CMAKE_CURRENT_LIST_DIR}/unused_srv.cmake")
