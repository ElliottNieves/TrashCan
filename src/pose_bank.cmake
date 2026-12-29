# This runs after packed_depth.cmake. Match the active D3D12 renderer only.
# All allocator resets, upload offsets, draw counts and guest-visible surfaces
# remain owned by the original code. The pose is an extra graphics consumer.
tp_edit("static void srv_write(u32 slot, ID3D12Resource* tex)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/pose_bank.inc\"\nstatic void srv_write(u32 slot, ID3D12Resource* tex)")
tp_edit("    ld_present_measure_init();" [=[    tp_pose_on=getenv("TP_POSE60")!=NULL;
    if(tp_pose_on)fprintf(stderr,"[tp-pose-bank] independent scene attachments enabled\n");
    ld_present_measure_init();]=])
tp_edit("    hd.NumDescriptors = LD_SWAP_BUFFERS + MAX_SURFACES;"
        "    hd.NumDescriptors = (LD_SWAP_BUFFERS + MAX_SURFACES) * tp_banks;")
tp_edit("    dhd.NumDescriptors = 1 + MAX_SURFACES;"
        "    dhd.NumDescriptors = (1 + MAX_SURFACES) * tp_banks;")
tp_edit("    hd.NumDescriptors = SRV_CPU_HEAP_SLOTS;"
        "    hd.NumDescriptors = SRV_CPU_HEAP_SLOTS * tp_banks;")
tp_edit("    hd.NumDescriptors = SRV_RING_TABLES * SRV_TABLE_SIZE;"
        "    hd.NumDescriptors = SRV_RING_TABLES * SRV_TABLE_SIZE * tp_banks;")

# Double only GPU-generated surfaces, never the backbuffer, ordinary guest
# texture uploads, readbacks, upload rings or movie scratch buffers.
string(FIND "${src}" "static u32 surface_get(u32 location" tp_bank_first)
string(FIND "${src}" "static int tp_resolve_depth(u32 slot" tp_bank_last)
if(tp_bank_first LESS 0 OR tp_bank_last LESS_EQUAL tp_bank_first)
    message(FATAL_ERROR "Review the range of render-surface allocations")
endif()
math(EXPR tp_bank_len "${tp_bank_last}-${tp_bank_first}")
string(SUBSTRING "${src}" 0 ${tp_bank_first} tp_bank_head)
string(SUBSTRING "${src}" ${tp_bank_last} -1 tp_bank_tail)
string(SUBSTRING "${src}" ${tp_bank_first} ${tp_bank_len} src)
tp_edit("g.dev->lpVtbl->CreateCommittedResource(" "tp_pose_resource(")
tp_edit("g.dev->lpVtbl->CreateRenderTargetView(" "tp_pose_rtv(")
tp_edit("g.list->lpVtbl->CopyTextureRegion(" "tp_pose_copy_region(")
tp_edit("    g.list->lpVtbl->CopyResource(g.list, s->fb_tex, s->tex);" [=[
    g.list->lpVtbl->CopyResource(g.list, s->fb_tex, s->tex);
    TP_MIRRORS g.list->lpVtbl->CopyResource(g.list,tp_twin(s->fb_tex),tp_twin(s->tex));]=])
tp_edit("    g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);" [=[
    g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);
    TP_MIRRORS {
        D3D12_CPU_DESCRIPTOR_HANDLE extra=tp_twin_rtv(rtv);
        g.list->lpVtbl->OMSetRenderTargets(g.list,1,&extra,FALSE,NULL);
        g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list,1,tp_twin_table(table));
        g.list->lpVtbl->DrawInstanced(g.list,3,1,0,0);
    }]=])
set(src "${tp_bank_head}${src}${tp_bank_tail}")
unset(tp_bank_head)
unset(tp_bank_tail)
tp_edit("g.dev->lpVtbl->CreateCommittedResource(g.dev, &dhp, D3D12_HEAP_FLAG_NONE, &drd,"
        "tp_pose_resource(g.dev, &dhp, D3D12_HEAP_FLAG_NONE, &drd,")
tp_edit("g.dev->lpVtbl->CreateDepthStencilView(" "tp_pose_dsv(")
tp_edit("g.dev->lpVtbl->CreateShaderResourceView(" "tp_pose_srv(")
tp_edit("g.dev->lpVtbl->CreateUnorderedAccessView(" "tp_pose_uav(")
tp_edit("g.list->lpVtbl->ClearDepthStencilView(" "tp_pose_clear_depth(")
tp_edit("g.list->lpVtbl->ClearRenderTargetView(" "tp_pose_clear_color(")

# Preserve readback and presentation transitions, which access only one bank.
string(FIND "${src}" "static int make_root_signature(void)" tp_bank_last)
if(tp_bank_last LESS 0)
    message(FATAL_ERROR "Review live draw barrier range")
endif()
string(SUBSTRING "${src}" ${tp_bank_last} -1 tp_bank_tail)
string(SUBSTRING "${src}" 0 ${tp_bank_last} src)
tp_edit("g.list->lpVtbl->ResourceBarrier(" "tp_pose_barrier(")
set(src "${src}${tp_bank_tail}")
unset(tp_bank_tail)

tp_edit([=[        g.dev, 1, &dst, &dst_size, SRV_TABLE_SIZE, src, NULL,
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);]=] [=[        g.dev, 1, &dst, &dst_size, SRV_TABLE_SIZE, src, NULL,
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    TP_MIRRORS {
        D3D12_CPU_DESCRIPTOR_HANDLE to=tp_pose_dst(dst),from[SRV_TABLE_SIZE];
        for(u32 j=0;j<SRV_TABLE_SIZE;j++)from[j]=tp_pose_cpu(src[j]);
        g.dev->lpVtbl->CopyDescriptors(g.dev,1,&to,&dst_size,SRV_TABLE_SIZE,from,NULL,
                                    D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }]=])
tp_edit([=[        g.dev, 1, cpu, srv_cpu((packed ? TP_ZUAV : UAV_ZDEPTH_BASE) + zindex),
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);]=] [=[        g.dev, 1, cpu, srv_cpu((packed ? TP_ZUAV : UAV_ZDEPTH_BASE) + zindex),
        D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    TP_MIRRORS {
        D3D12_CPU_DESCRIPTOR_HANDLE extra=tp_pose_dst(cpu);
        g.dev->lpVtbl->CopyDescriptorsSimple(g.dev,1,extra,
            tp_pose_cpu(srv_cpu((packed ? TP_ZUAV : UAV_ZDEPTH_BASE)+zindex)),
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        extra.ptr-=g.srv_step;
        g.dev->lpVtbl->CopyDescriptorsSimple(g.dev,1,extra,
            tp_pose_cpu(srv_cpu(SRV_DEPTH_SOURCE_BASE+zindex)),
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }]=])
tp_edit("        (z->snapshot_h * tp_scale + 7u) / 8u, 1);" [=[        (z->snapshot_h * tp_scale + 7u) / 8u, 1);
    TP_MIRRORS {
        g.list->lpVtbl->SetComputeRootDescriptorTable(g.list,0,tp_twin_table(source_table));
        g.list->lpVtbl->SetComputeRootDescriptorTable(g.list,1,tp_twin_table(destination_table));
        g.list->lpVtbl->Dispatch(g.list,(z->snapshot_w*tp_scale+7u)/8u,(z->snapshot_h*tp_scale+7u)/8u,1);
    }]=])

tp_edit([=[    for (u32 i = 0; i < g.n_retired_textures; i++)
        g.retired_textures[i]->lpVtbl->Release(g.retired_textures[i]);]=] [=[    for (u32 i = 0; i < g.n_retired_textures; i++){
        tp_pose_retire(g.retired_textures[i]);
        g.retired_textures[i]->lpVtbl->Release(g.retired_textures[i]);
    }]=])
tp_edit("    ld_flush(LD_FLUSH_SHUTDOWN);" "    ld_flush(LD_FLUSH_SHUTDOWN);\n    tp_pose_drop();")
