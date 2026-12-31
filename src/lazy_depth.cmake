# After packed_depth.cmake and pose.cmake. Packed colour reads and ordinary
# R32 depth reads share the source SRV but use independent result textures.
# Keep the original growth allocator, including its mirrored descriptors,
# old-resource retirement and resolve invalidation, for both R32 paths.
tp_edit([=[static void zdepth_grow_snapshot(u32 i, u32 rt_w, u32 rt_h)
{
    zdepth_t* z = &g.zdepths[i];
    if (!z->snapshot) return;
    u32 nw = rt_w < z->w ? rt_w : z->w, nh = rt_h < z->h ? rt_h : z->h;
    if (nw < z->snapshot_w) nw = z->snapshot_w;
    if (nh < z->snapshot_h) nh = z->snapshot_h;
    if (nw == z->snapshot_w && nh == z->snapshot_h) return;]=]
[=[static void tp_allocate_r32(u32 i,u32 nw,u32 nh)
{
    zdepth_t* z = &g.zdepths[i];]=])
tp_edit([=[    fprintf(stderr, "[zetatrack] snapshot %u:0x%X grown %ux%u -> %ux%u\n",
            z->location, z->offset, z->snapshot_w, z->snapshot_h, nw, nh);]=]
[=[    if(z->snapshot)
        fprintf(stderr,"[zetatrack] snapshot %u:0x%X grown %ux%u -> %ux%u\n",
                z->location,z->offset,z->snapshot_w,z->snapshot_h,nw,nh);
    else
        fprintf(stderr,"[tp-depth] native R32 %u:%08x %ux%u\n",z->location,z->offset,nw,nh);]=])
tp_edit("/* Returns DSV slot 1+i. Slot 0 is the legacy shared depth fallback. */"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/lazy_depth.inc\"\n/* Returns DSV slot 1+i. Slot 0 is the legacy shared depth fallback. */")

string(FIND "${src}" "    /* D3D12 forbids a partial CopyTextureRegion from a depth/stencil" tp_r32_begin)
string(FIND "${src}" "    tp_pose_clear_depth(\n        g.list, dsv_handle(1 + slot)," tp_r32_end)
if(tp_r32_begin LESS 0 OR tp_r32_end LESS_EQUAL tp_r32_begin)
    message(FATAL_ERROR "Review eager depth snapshot creation")
endif()
math(EXPR tp_r32_length "${tp_r32_end}-${tp_r32_begin}")
string(SUBSTRING "${src}" ${tp_r32_begin} ${tp_r32_length} tp_r32_block)
tp_edit("${tp_r32_block}" [=[    tp_r32_failed[slot]=0;
    srv_write_depth_source(SRV_DEPTH_SOURCE_BASE + slot, z->tex);
]=])
unset(tp_r32_block)

# The unnormalized PSO key needs the backing dimensions only when the
# ordinary depth view can really be allocated. Preserve guest UVs on failure.
tp_edit([=[                if (z->snapshot && (z->had_write || z->snapshot_valid) &&
                    z->snapshot_w >= ut.width &&
                    z->snapshot_h >= ut.height) {]=]
[=[                if (z->snapshot_w >= ut.width && z->snapshot_h >= ut.height &&
                    tp_r32_ready(zi)) {]=])
tp_edit("return slot && tp_resolve_depth(slot,&g.zdepths[slot-1],0);"
        "return slot && tp_r32_ready(slot-1) && tp_resolve_depth(slot,&g.zdepths[slot-1],0);")
