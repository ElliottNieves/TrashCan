include("${CMAKE_CURRENT_LIST_DIR}/pose_bank.cmake")
tp_edit("static void srv_write(u32 slot, ID3D12Resource* tex)" "#include \"${CMAKE_CURRENT_LIST_DIR}/pose_history.inc\"\nstatic void srv_write(u32 slot, ID3D12Resource* tex)")
tp_edit("    bd.Width = VERT_BUFFER_SIZE;" "    bd.Width = VERT_BUFFER_SIZE+((tp_banks-1)*TP_SKIN_BYTES);")
tp_edit("    bd.Width = CB_RING_BYTES;" "    bd.Width = CB_RING_BYTES*tp_banks;")
tp_edit("    tp_pose_on=getenv(\"TP_POSE60\")!=NULL;" [=[    tp_pose_on=getenv("TP_POSE60")!=NULL;
    tp_banks=tp_pose_on?(getenv("TP_POSE120")?4u:2u):1u;
    tp_identity=getenv("TP_POSE_IDENTITY")!=NULL;
    tp_pose_log=tp_pose_on && getenv("TP_GRID_BENCH");
    tp_skin_enabled=tp_pose_on && !tp_identity && !getenv("TP_RIGID_ONLY");]=])
tp_edit("    ld_surface_note_write(target, LD_SURFACE_WRITE_DRAW);" "#include \"${CMAKE_CURRENT_LIST_DIR}/pose_draw.inc\"\n    ld_surface_note_write(target, LD_SURFACE_WRITE_DRAW);")
tp_edit("    g.list->lpVtbl->CopyResource(g.list, bb, srcimg);" [=[    g.list->lpVtbl->CopyResource(g.list, bb, srcimg);
    if(snapshot) TP_MIRRORS {
        if(!tp_twin(srcimg))continue;
        extern void *tp_pace_extra(unsigned);
        ID3D12Resource *extra=tp_pace_extra(tp_bank);
        if(extra){
            D3D12_RESOURCE_BARRIER pair[2]={bar[0],bar[1]};
            pair[0].Transition.pResource=tp_twin(srcimg);
            pair[1].Transition.pResource=extra;
            g.list->lpVtbl->ResourceBarrier(g.list,2,pair);
            g.list->lpVtbl->CopyResource(g.list,extra,tp_twin(srcimg));
            for(int i=0;i<2;i++){
                pair[i].Transition.StateAfter=pair[i].Transition.StateBefore;
                pair[i].Transition.StateBefore=i?D3D12_RESOURCE_STATE_COPY_DEST:D3D12_RESOURCE_STATE_COPY_SOURCE;
            }
            g.list->lpVtbl->ResourceBarrier(g.list,2,pair);
        }
    }]=])
# The display may wait for an old swap buffer to be retired. Reserve RTV keys
# up front but allocate the third DXGI buffer only in the two-scene mode.
tp_edit("#define LD_SWAP_BUFFERS  2" "#define LD_SWAP_BUFFERS  3")
tp_edit("scd.BufferCount = LD_SWAP_BUFFERS;" "scd.BufferCount = tp_pose_on && !getenv(\"TP_POSE_DOUBLE\") ? LD_SWAP_BUFFERS : 2;")
tp_edit("for (u32 i = 0; i < LD_SWAP_BUFFERS; i++) {" "for (u32 i = 0; i < scd.BufferCount; i++) {")
tp_edit("    tp_gpu_start();" [=[
    if(!tp_pace_init(g.dev,g.queue,g.swap,width*tp_scale,height*tp_scale) &&
       (width*tp_scale!=scd.Width || height*tp_scale!=scd.Height)){
        fprintf(stderr,"[tp-display] Cannot resize output without the presentation pass.\n");
        return -1;
    }
    extern int tp_pose_active(void);
    extern unsigned tp_active_views(void);
    if(tp_banks>tp_active_views())tp_banks=tp_active_views();
    if(tp_banks<2)tp_pose_on=0;
    if(tp_pose_on && tp_pose_active() && !getenv("TP_POSE_SHARED")){
        ID3D12CommandQueue *scene=NULL;
        if(SUCCEEDED(g.dev->lpVtbl->CreateCommandQueue(g.dev,&qd,&IID_ID3D12CommandQueue,(void**)&scene))){
            tp_display_queue=g.queue;
            g.queue=scene;
            g.queue->lpVtbl->SetName(g.queue,L"TrashCan scene queue");
        }
    }
    if(tp_pose_on)fprintf(stderr,"[tp-display] buffers=%u separate=%d\n",scd.BufferCount,tp_display_queue!=NULL);
    tp_title_prepare(g.dev);
    tp_gpu_start();]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" "    tp_title_expire();\n    ld_flush(LD_FLUSH_PRESENT);")
tp_edit("    if (composite && !ld_movie_overlay_ensure()) {" [=[    if(tp_display_queue){
        ld_flush(LD_FLUSH_MOVIE);
        tp_display_restore();
    }
    if (composite && !ld_movie_overlay_ensure()) {]=])
tp_edit("    tp_pose_drop();" "    tp_display_restore();\n    tp_pose_drop();")

tp_edit("    DXGI_SWAP_CHAIN_DESC1 scd = {0};" [=[    DXGI_SWAP_CHAIN_DESC1 scd = {0};
    extern unsigned tp_swap_flags(void*);
    scd.Flags=tp_swap_flags(factory);
    extern unsigned tp_choose_views(void*,void*,unsigned,unsigned);
    if(tp_pose_on){
        tp_banks=tp_choose_views(factory,g.dev,width*tp_scale,height*tp_scale);
        // A shader-visible CBV/SRV/UAV heap has at most one million entries.
        // Keep the established 4096-table ring whenever it fits.
        tp_srv_count=1000000u/(tp_banks*SRV_TABLE_SIZE);
        if(tp_srv_count>4096u)tp_srv_count=4096u;
    }]=])
