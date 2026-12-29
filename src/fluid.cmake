tp_edit("        if(!u && tp_gpu.enabled)tp_draw_part(3);" [=[
        if(!u && tp_gpu.enabled)tp_draw_part(3);
        if(!u && t.location==1 && t.width==256 && t.height==256 && t.format==0xba &&
           sf.color_offset[0]==0x06f19000 && (t.offset==0x02608400 || t.offset==0x02688400)){
            static int trace=-1;
            if(trace<0)trace=getenv("TP_TRACE_FLUID")!=NULL;
            if(trace && g_ld_frames%120==0) {
                const u8 *src=guest_ptr(t.location,t.offset,524288);
                u32 nz=0;
                if(src)for(u32 i=0;i<524288;i+=8){
                    u64 v=0;memcpy(&v,src+i,8);nz+=v!=0;
                }
                fprintf(stderr,"[tp-fluid] f=%u off=%08x pitch=%u nz=%u src=%p hash=%llx\n",
                        g_ld_frames,t.offset,t.pitch,nz,(const void*)src,
                        (unsigned long long)(src?tp_source_hash(src,524288):0));
            }
        }
]=])
tp_edit("static void ld_flush(ld_flush_reason reason)" "#include \"${CMAKE_CURRENT_LIST_DIR}/fluid.inc\"\nstatic void ld_flush(ld_flush_reason reason)")
tp_edit("    if(tp_gpu.enabled)tp_gpu_stop_list();" "    if(tp_field.mask)tp_field_copy_out();\n    if(tp_gpu.enabled)tp_gpu_stop_list();")
tp_edit("    if(tp_gpu.enabled)tp_gpu_finish(reason,tp_submit,tp_wait);" "    if(tp_field.mask)tp_field_complete(reason);\n    if(tp_gpu.enabled)tp_gpu_finish(reason,tp_submit,tp_wait);")
tp_edit("    tp_gpu_start();" "    tp_field_init();\n    tp_gpu_start();")
tp_edit("    tp_pose_drop();" "    tp_field_close();\n    tp_pose_drop();")
tp_edit("    rd.Width = want_w * tp_scale; rd.Height = want_h * tp_scale;" [=[
    const u32 field_scale=tp_field_index(location,offset,want_w,want_h,want_fmt)>=0?1u:tp_scale;
    rd.Width = want_w * field_scale; rd.Height = want_h * field_scale;]=])
tp_edit("    dvp.Width *= tp_scale; dvp.Height *= tp_scale;\n    sc.left *= tp_scale; sc.top *= tp_scale;\n    sc.right *= tp_scale; sc.bottom *= tp_scale;" [=[
    const u32 draw_scale=tp_target_scale(&g.surfaces[target]);
    dvp.Width *= draw_scale; dvp.Height *= draw_scale;
    sc.left *= draw_scale; sc.top *= draw_scale;
    sc.right *= draw_scale; sc.bottom *= draw_scale;]=])
foreach(dim IN ITEMS w h)
    tp_edit("= surface->${dim} * tp_scale;" "= surface->${dim} * tp_target_scale(surface);")
endforeach()
# The descriptor ring may retire a previous draw here. Import the current
# destination only after that fence, while it is still a render target.
tp_edit("    D3D12_RESOURCE_BARRIER bar = {0};\n    bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;\n    bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;\n    for (u32 k = 0; k < n_surf_used; k++) {" [=[
    tp_field_import(target);
    D3D12_RESOURCE_BARRIER bar = {0};
    bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    for (u32 k = 0; k < n_surf_used; k++) {]=])
tp_edit("        tp_pose_clear_color(g.list, rtv, col, 0, NULL);" [=[
        tp_field_import(target);
        tp_pose_clear_color(g.list, rtv, col, 0, NULL);
        tp_field_written(target);]=])
tp_edit("    ld_surface_note_write(target, LD_SURFACE_WRITE_DRAW);" "    tp_field_written(target);\n    ld_surface_note_write(target, LD_SURFACE_WRITE_DRAW);")
tp_edit("            static int trace=-1;\n            if(trace<0)trace=getenv(\"TP_TRACE_FLUID\")" [=[
            if(tp_fluid_on && t.enabled && t.pitch==2048 && t.remap==0xaae4){
                const u32 grid=surface_get(1,t.offset,256,256,DXGI_FORMAT_R16G16B16A16_FLOAT);
                if(grid!=LD_INVALID_SURFACE){
                    g.surfaces[grid].pitch=2048;
                    tp_field_import(grid);
                }
            }
            static int trace=-1;
            if(trace<0)trace=getenv("TP_TRACE_FLUID")]=])
tp_edit("void rsx_live_draw_flush(void)\n{" [=[
void tp_field_release(void){
    if(g.ready && tp_field.mask)ld_flush(LD_FLUSH_GUEST_REFERENCE);
}
void rsx_live_draw_flush(void)
{]=])

# Isolate scene-water validation from the independent 256-cell field bridge.
# Bracket only the real draw; never sample a deferred second-pose attachment.
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/fluid.inc\""
        "#include \"${CMAKE_CURRENT_LIST_DIR}/fluid.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_trace.inc\"")
tp_edit("    tp_field_init();" "    tp_field_init();\n    tp_water_trace_init();")
tp_edit("        static int trace_lines=-1;"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/water_points.inc\"\n        static int trace_lines=-1;")
string(FIND "${src}" "    const u32 prim = g.rsx.current_primitive" water_const_prim)
if(NOT water_const_prim EQUAL -1)
    tp_edit("    const u32 prim = g.rsx.current_primitive" "    u32 prim = g.rsx.current_primitive")
endif()
tp_edit("    int indexed = 0;" "#include \"${CMAKE_CURRENT_LIST_DIR}/water_billboard.inc\"\n    int indexed = 0;")
tp_edit("    rsx_vertex_fetch_plan_prepare(&dc.fetch_plan, dc.refs, dc.n_refs);"
        "    rsx_vertex_fetch_plan_prepare(&dc.fetch_plan, dc.refs, dc.n_refs);\n#include \"${CMAKE_CURRENT_LIST_DIR}/water_fetch.inc\"")
tp_edit("    tp_field_close();" "    tp_water_trace_close();\n    tp_field_close();")
tp_edit("    if(tp_field.mask)tp_field_complete(reason);"
        "    if(tp_field.mask)tp_field_complete(reason);\n    if(tp_water_trace.pending)tp_water_trace_finish();")
tp_edit("    {\n        const u64 serial = ++g_ld_recent_draw_total;" [=[
    int tp_water_part_id = tp_water_trace.mode && (n_tri == 300 || n_tri == 4800) ?
        tp_water_trace_begin(target,n_tri,uploaded_vertices,vertex_stride,vertex_data) : -1;
    {
        const u64 serial = ++g_ld_recent_draw_total;]=])
tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/pose_draw.inc\""
        "    if(tp_water_part_id>=0)tp_water_trace_end(target,(unsigned)tp_water_part_id);\n#include \"${CMAKE_CURRENT_LIST_DIR}/pose_draw.inc\"")
