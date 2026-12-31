# Only the live renderer. Leave the standalone shader builder unchanged.
tp_edit("    tp_pso_start();" "    tp_samples=tp_ms_start();\n    tp_pso_start();")
tp_edit("    if(tp_banks<2)tp_pose_on=0;" [=[    if(tp_banks<2)tp_pose_on=0;
    if(tp_samples)tp_ms_prepare(g.dev,width*tp_scale,height*tp_scale,tp_pose_on?tp_banks:1);]=])
tp_edit("    HRESULT hr = tp_pso_create(&pd, &pso, rs, vs_hash, ps_hash, vs_length, ps_length);"
        "    HRESULT hr = tp_pso_create(&pd, &pso, rs, vs_hash, ps_hash, vs_length, ps_length);\n    if(tp_samples && SUCCEEDED(hr))tp_ms_compile(g.dev,g.n_psos,pso,&pd);")
tp_edit("    tp_pose_rtv(g.dev, s->tex," [=[    if(tp_samples && s->offset==0x06839000 && !s->location)
        tp_scene_rtv=rtv_handle(LD_SWAP_BUFFERS+slot);
    tp_pose_rtv(g.dev, s->tex,]=])
tp_edit("        g.dev, z->tex, &dsvd, dsv_handle(1 + slot));" [=[        g.dev, z->tex, &dsvd, dsv_handle(1 + slot));
    if(tp_samples && z->offset==0x06a59000 && !z->location)tp_scene_dsv=dsv_handle(1+slot);]=])
tp_edit("        tp_queue_this=tp_primary_targets(n_mrt,rtvs,have_dsv ? &dsv : NULL," [=[        if(tp_samples && tp_ms_select(target,current_zslot,n_mrt,tp_cb.slot,pso)==2)tp_bind_reset();
        tp_queue_this=tp_primary_targets(n_mrt,rtvs,have_dsv ? &dsv : NULL,]=])
tp_edit("    tp_pose_drop();" "    tp_ms_stop();\n    tp_pose_drop();")
