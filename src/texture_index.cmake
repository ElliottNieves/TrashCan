# Only narrow the starting point for ordinary texture descriptor lookups.
# Preserve all live comparisons, content refresh, LRU updates and alias paths.
tp_edit("static u32 texture_srv_slot(const rsx_dsp_texture* t)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_index.inc\"\nstatic u32 texture_srv_slot(const rsx_dsp_texture* t)")
tp_edit("        rsx_dsp_get_texture(&g.rsx, unit, &texture);"
        "        if(!tp_tex_needed(&g.rsx,unit,TP_TEX_CUBE))continue;\n        rsx_dsp_get_texture(&g.rsx, unit, &texture);")
tp_edit("        rsx_dsp_texture ut; rsx_dsp_get_texture(&g.rsx, uu, &ut);"
        "        if(!tp_tex_needed(&g.rsx,uu,TP_TEX_UNNORM))continue;\n        rsx_dsp_texture ut; rsx_dsp_get_texture(&g.rsx, uu, &ut);")
# Keep the unit-zero diagnostic and timeline boundary exactly where they are.
tp_edit([=[        rsx_dsp_texture t; rsx_dsp_get_texture(&g.rsx, u, &t);
        if(!u && tp_gpu.enabled)tp_draw_part(3);]=]
        [=[        if(u && !tp_tex_needed(&g.rsx,u,TP_TEX_ENABLED))continue;
        rsx_dsp_texture t; rsx_dsp_get_texture(&g.rsx, u, &t);
        if(!u && tp_gpu.enabled)tp_draw_part(3);]=])
tp_edit([=[    for (u32 i = 0; i < g.n_textures; i++) {
        texcache_t* entry = &g.textures[i];]=]
        [=[    const u32 start=tp_tex_candidate(g.textures,g.n_textures,t);
    for (u32 i = start; i < g.n_textures; i++) {
        texcache_t* entry = &g.textures[i];]=])
tp_edit([=[        *entry = replacement;
        write_texture_srv(index, entry);]=]
        [=[        *entry = replacement;
        tp_tex_changed();
        write_texture_srv(index, entry);]=])
tp_edit([=[        if (!cache_was_full)
            g.textures[index] = replacement;]=]
        [=[        if (!cache_was_full) {
            g.textures[index] = replacement;
            tp_tex_changed();
        }]=])
tp_edit("    tp_gpu_start();" [=[    memset(&tp_tex_index,0,sizeof(tp_tex_index));
    tp_tex_index.enabled=!tp_draw_reference && !getenv("TP_TEXTURE_LINEAR");
    tp_tex_index.check=tp_draw_check;
    fprintf(stderr,"[tp-tex-index] enabled=%d check=%d\n",tp_tex_index.enabled,tp_tex_index.check);
    tp_gpu_start();]=])
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" [=[    if(tp_tex_index.enabled && (tp_pose_log || tp_draw_check || tp_gpu.enabled) && g_ld_frames%120==0)
        fprintf(stderr,"[tp-tex-index] frame=%u lookups=%llu candidates=%llu checked=%llu rebuilds=%llu gates=%llu\n",
                g_ld_frames,tp_tex_index.lookups,tp_tex_index.candidates,tp_tex_index.checked,tp_tex_index.rebuilds,tp_tex_index.gates);
    ld_flush(LD_FLUSH_PRESENT);]=])
