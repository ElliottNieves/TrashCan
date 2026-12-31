# Include after texture.cmake and the pose hooks. Revalidate a reused
# manual or splash address with the same full key used on the first draw.
tp_edit("static ID3D12Resource* create_texture_mipped(DXGI_FORMAT fmt, const tex_level_t* lv, u32 n)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/texture_pages.inc\"\nstatic ID3D12Resource* create_texture_mipped(DXGI_FORMAT fmt, const tex_level_t* lv, u32 n)")
tp_edit([=[    ID3D12Resource* tex = NULL;
    if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd,]=]
        [=[    ID3D12Resource* tex = tp_tex_place(&rd);
    if (!tex && FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd,]=])
target_link_libraries(${PORT_TARGET} PRIVATE bcrypt)
# Avoid thousands of short row copies for tightly packed uploads. Padded
# D3D12 footprints still need the original row-by-row placement.
tp_edit([=[        for (u32 y = 0; y < lv[m].rows; y++)
            memcpy(g.upload_mapped + start + (size_t)y * pitch,
                   lv[m].data + (size_t)y * lv[m].row_bytes, lv[m].row_bytes);]=]
        [=[        if (pitch == lv[m].row_bytes)
            memcpy(g.upload_mapped + start,lv[m].data,(size_t)pitch * lv[m].rows);
        else for (u32 y = 0; y < lv[m].rows; y++)
            memcpy(g.upload_mapped + start + (size_t)y * pitch,
                   lv[m].data + (size_t)y * lv[m].row_bytes, lv[m].row_bytes);]=])
# The first splash and menu each upload many textures at once. Compressed
# originals fit the normal heap. Reserve more space only with a pack.
tp_edit("#define UPLOAD_SIZE      (64u * 1024 * 1024)" [=[static u32 tp_upload_capacity=64u<<20;
#define UPLOAD_SIZE tp_upload_capacity]=])
tp_edit("    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = UPLOAD_SIZE;" [=[
    tp_upload_capacity=(getenv("TP_ART_PACK") ? 256u : 64u)<<20;
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = UPLOAD_SIZE;]=])
tp_edit("    D3D12_RANGE rr = {0, 0};\n    g.upload->lpVtbl->Map" [=[
    if(!g.upload && tp_upload_capacity>(64u<<20)){
        tp_upload_capacity=64u<<20;
        bd.Width=tp_upload_capacity;
        g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &bd,
            D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void**)&g.upload);
    }
    if(!g.upload)return 0;
    D3D12_RANGE rr = {0, 0};
    g.upload->lpVtbl->Map]=])
tp_edit("    u32 cubemap;\n    ID3D12Resource* tex;"
        "    u32 cubemap;\n    u32 tp_art_rgba, tp_prompt, tp_region, tp_art_kind;\n    ID3D12Resource* tex;")
tp_edit("static void write_texture_srv("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/artpack.inc\"\nstatic void write_texture_srv(")
# An overridden BC texture contains post-remap RGBA, just like a decoded
# uncompressed texture. Never bind it as a BC SRV or apply the remap twice.
tp_edit("} else if (compressed && entry->remap != 0xAAE4) {"
        "} else if (compressed && !entry->tp_art_rgba && entry->remap != 0xAAE4) {")
tp_edit("                    entry->tex = replacement;\n                    entry->content_hash = hash;"
        "                    entry->tex = replacement;\n                    entry->tp_art_rgba = tp_custom;\n                    entry->tp_art_kind = tp_kind;\n                    entry->tp_prompt = tp_tag;\n                    entry->content_hash = hash;")
tp_edit("        replacement.tex = decode_guest_texture_profiled(t, remap, initial_src);" [=[
        if (tp_art.enabled && readable)
            replacement.tex = tp_art_texture(t, remap, initial_src, replacement.content_hash,
                                              &replacement.tp_prompt, &replacement.tp_art_kind);
        if (replacement.tex)
            replacement.tp_art_rgba = 1;
        else
            replacement.tex = decode_guest_texture_profiled(t, remap, initial_src);]=])
tp_edit("            if (readable && hash != entry->content_hash) {"
        "            if (readable && (hash != entry->content_hash || tp_prompt_changed(entry->tp_prompt))) {")
# A split-screen draw may bind the same RSX address for both players.
# Keep separate descriptors so one player cannot overwrite the other's glyph.
tp_edit("    const u32 start=tp_tex_candidate(g.textures,g.n_textures,t);" [=[
    tp_prompt_region=tp_prompt_size(t)?tp_prompt_side():0;
    const u32 start=tp_tex_candidate(g.textures,g.n_textures,t);]=])
tp_edit("        if (refresh_enabled && entry->tex &&" [=[
        if(entry->tp_prompt && entry->tp_region!=tp_prompt_region)continue;
        if (refresh_enabled && entry->tex &&]=])
tp_edit("    replacement.last_hash_frame = g_ld_frames;" "    replacement.tp_region=tp_prompt_region;\n    replacement.last_hash_frame = g_ld_frames;")
# A rotating caption may reuse the same texture address. Revalidate on
# each real byte change and keep the normal decode on any mismatch.
tp_edit("                ID3D12Resource* replacement =\n                    decode_guest_texture_profiled(t, remap, upload_src);" [=[                u32 tp_tag=0,tp_kind=0;
                ID3D12Resource* replacement = NULL;
                if(tp_art.enabled){
                    if(tp_prompt_size(t) || entry->tp_art_kind ||
                       (t->width==1024 && t->height==1024 && t->location==0 && t->mipmaps<=1 &&
                        ((t->format&TEX_FMT_BASE_MASK)==TEX_FMT_DXT1 ||
                         (t->format&TEX_FMT_BASE_MASK)==TEX_FMT_DXT23 ||
                         (t->format&TEX_FMT_BASE_MASK)==TEX_FMT_DXT45)))
                        replacement=tp_art_texture(t,remap,upload_src,hash,&tp_tag,&tp_kind);
                    else replacement=tp_art_caption(t,remap,upload_src);
                }
                u32 tp_custom=replacement!=NULL;
                if(!replacement)replacement=decode_guest_texture_profiled(t,remap,upload_src);]=])
# Select an existing slot only on a miss. Preserve the original full-cache
# failure path so a failed replacement leaves the old descriptor intact.
tp_edit([=[    const int cache_was_full = g.n_textures >= MAX_TEXTURES;
    if (!cache_was_full) {]=] [=[    const u32 tp_cold=tp_art_cold_slot(g.textures,g.n_textures,g_ld_frames,
                                        refresh_enabled,g.n_retired_textures);
    const int cache_was_full = tp_cold!=MAX_TEXTURES || g.n_textures >= MAX_TEXTURES;
    if (tp_cold!=MAX_TEXTURES) {
        index=tp_cold;
        evicted=g.textures[index].tex;
    } else if (!cache_was_full) {]=])
# Commit via the existing fence queue, address-index invalidation and
# mirrored SRV writes. Never release the resource directly.
tp_edit([=[        if (evicted)
            retire_texture(evicted);]=] [=[        if (tp_cold!=MAX_TEXTURES) {
            ++g_ld_texture_cache_evictions;
            if(tp_art.timing)fprintf(stderr,"[tp-art-retire] frame=%u slot=%u kind=%s age=%u bytes=67108864\n",
                g_ld_frames,index,entry->tp_art_kind==TP_ART_SPLASH?"splash":"manual",
                g_ld_frames-entry->last_hash_frame);
        }
        if (evicted)
            retire_texture(evicted);]=])
# Start only the independent manifest read and decompression. Join before
# the first fallible presentation setup and before any art lookup.
tp_edit("    tp_prepare_shaders();" [=[    const int tp_early_art=tp_art_parallel_start();
    HANDLE tp_reader=NULL;
    if(tp_early_art)tp_art_init(&tp_reader);
    tp_prepare_shaders();]=])
tp_edit("    if(!tp_pace_init(g.dev," [=[    tp_art_join(tp_reader);
    if(!tp_pace_init(g.dev,]=])
tp_edit([=[        fprintf(stderr,"[tp-display] Cannot resize output]=] [=[        if(tp_early_art)tp_art_close();
        fprintf(stderr,"[tp-display] Cannot resize output]=])
tp_edit("    tp_gpu_start();" "    if(!tp_early_art)tp_art_init(NULL);\n    tp_gpu_start();")
tp_edit("    ld_flush(LD_FLUSH_PRESENT);" "    tp_menu_stage();\n    tp_page_stage();\n    ld_flush(LD_FLUSH_PRESENT);")
tp_edit("    tp_release_textures();" "    tp_art_close();\n    tp_release_textures();\n    tp_tex_pages_close();")
