# Keep the upstream allocation/growth and retirement paths. Only the
# required extent changes for recognized, bounded offscreen passes.
tp_edit("static u32 zdepth_get(u32 location, u32 offset, u32 rt_w, u32 rt_h)"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/pose_depth_extent.h\"\nstatic u32 zdepth_get(u32 location,u32 offset,u32 rt_w,u32 rt_h,const u32 *targets,u32 count)")
tp_edit([=[    u32 want_w = rt_w > g.width ? rt_w : g.width;
    u32 want_h = rt_h > g.height ? rt_h : g.height;]=]
[=[    u32 want_w,want_h;
    tp_depth_extent(location,offset,rt_w,rt_h,targets,count,&want_w,&want_h);]=])
tp_edit("zdepth_get(sf.zeta_location, sf.zeta_offset, sf.clip_w, sf.clip_h)"
        "zdepth_get(sf.zeta_location,sf.zeta_offset,sf.clip_w,sf.clip_h,mrt,n_mrt)")
tp_edit([=[zdepth_get(sf.zeta_location, sf.zeta_offset,
                                     sf.clip_w, sf.clip_h);]=]
        "zdepth_get(sf.zeta_location,sf.zeta_offset,sf.clip_w,sf.clip_h,&target,1);")
tp_edit("if (z->w >= want_w && z->h >= want_h) {"
        "if (z->tex && z->w >= want_w && z->h >= want_h) {")
