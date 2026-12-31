# Preserve guest layout, dimensions, UV math and texture uploads. Only the
# D3D12 resource extents, rasterization state and GPU copies use host pixels.
set(video "${PS3RECOMP_DIR}/libs/video")
file(READ "${video}/rsx_live_draw.c" src)
tp_edit("static u32 g_ld_frames = 0;" "static u32 g_ld_frames = 0;\nstatic u32 tp_scale = 1;")
tp_edit("g.width = width; g.height = height;" [=[
    g.width = width; g.height = height;
    const char *scale_str = getenv("TP_RENDER_SCALE");
    if (scale_str && atoi(scale_str)>=2 && atoi(scale_str)<=4)
        tp_scale = (u32)atoi(scale_str);
    fprintf(stderr,"[resolution] guest=%ux%u render=%ux%u scale=%u\n",
        width,height,width*tp_scale,height*tp_scale,tp_scale);
]=])
foreach(dim IN ITEMS "rd.Width = want_w" "rd.Height = want_h" "rd.Width = nw" "rd.Height = nh"
        "snapshot_rd.Width = z->snapshot_w" "snapshot_rd.Height = z->snapshot_h"
        "scd.Width = width" "scd.Height = height" "drd.Width = width" "drd.Height = height"
        "const u32 width = surface->w" "const u32 height = surface->h")
    tp_edit("${dim};" "${dim} * tp_scale;")
endforeach()
tp_edit("rd.Width = w; rd.Height = h; rd.Alignment = 0;" "rd.Width = w * tp_scale; rd.Height = h * tp_scale; rd.Alignment = 0;")
tp_edit("0, 0, 0, w, h, 1 };" "0, 0, 0, w * tp_scale, h * tp_scale, 1 };")
tp_edit("z->snapshot_w + 7u" "z->snapshot_w * tp_scale + 7u")
tp_edit("z->snapshot_h + 7u" "z->snapshot_h * tp_scale + 7u")
tp_edit("g.list->lpVtbl->RSSetViewports(g.list, 1, &dvp);" [=[
    dvp.Width *= tp_scale; dvp.Height *= tp_scale;
    sc.left *= tp_scale; sc.top *= tp_scale;
    sc.right *= tp_scale; sc.bottom *= tp_scale;
    g.list->lpVtbl->RSSetViewports(g.list, 1, &dvp);
]=])
tp_edit("const u32 c[5] = {sx, sy, dx, dy, k};" "sx*=tp_scale; sy*=tp_scale; dx*=tp_scale; dy*=tp_scale; w*=tp_scale; h*=tp_scale;\n    const u32 c[5] = {sx, sy, dx, dy, k};")
tp_edit("D3D12_VIEWPORT vp = { (float)dx, (float)dy, (float)dw, (float)dh," "dx*=tp_scale; dy*=tp_scale; dw*=tp_scale; dh*=tp_scale;\n    D3D12_VIEWPORT vp = { (float)dx, (float)dy, (float)dw, (float)dh,")
tp_edit("D3D12_BOX box = { sx, sy, 0, sx + w, sy + h, 1 };" "D3D12_BOX box = { sx*tp_scale, sy*tp_scale, 0, (sx+w)*tp_scale, (sy+h)*tp_scale, 1 };")
tp_edit("dx, dy, 0, &sl, &box" "dx*tp_scale, dy*tp_scale, 0, &sl, &box")
tp_edit("dx, dy, 0, &s, &box" "dx*tp_scale, dy*tp_scale, 0, &s, &box")
# The full-scene copy has padding at the end of each row. Width controls
# normalized sampling. Keep the pitch in bytes for guest address calculations.
tp_edit("surface_get(dst_loc, dst_abs, dst_pitch / 4u, h," [=[surface_get(dst_loc, dst_abs,
             (dst_loc==0 && dst_abs==0x06c79000 && src_abs==0x06839000 &&
              w==960 && h==540 && dst_pitch==4096) ? w : dst_pitch / 4u, h,]=])
tp_edit("di = (int)slot;\n        if (w >" "di = (int)slot;\n        g.surfaces[di].pitch = dst_pitch;\n        if (w >")
tp_edit("g.surfaces[target].w, g.surfaces[target].h,\n                (unsigned long long)(nb" "g.surfaces[target].w*tp_scale, g.surfaces[target].h*tp_scale,\n                (unsigned long long)(nb")
tp_edit("ID3D12Resource* bb = g.backbuf[bbi];\n\n    D3D12_RESOURCE_BARRIER bar[2]" [=[ID3D12Resource* bb = g.backbuf[bbi];
    {
        static unsigned reported;
        D3D12_RESOURCE_DESC src_desc, dst_desc;
        srcimg->lpVtbl->GetDesc(srcimg,&src_desc);
        bb->lpVtbl->GetDesc(bb,&dst_desc);
        if (src_desc.Width!=dst_desc.Width || src_desc.Height!=dst_desc.Height) {
            if (reported<10) fprintf(stderr,"[resolution] incompatible present %llux%u -> %llux%u\n",
                src_desc.Width,src_desc.Height,dst_desc.Width,dst_desc.Height);
            ++reported;
            return;
        }
        if (!reported++) fprintf(stderr,"[resolution] D3D12 surface=%llux%u copy target=%llux%u\n",
            src_desc.Width,src_desc.Height,dst_desc.Width,dst_desc.Height);
    }

    D3D12_RESOURCE_BARRIER bar[2]]=])
include("${CMAKE_CURRENT_LIST_DIR}/timeline.cmake")
# A host refresh can present the same guest flip twice. Pair diagnostic
# readbacks by the real request counter and capture only its first surface.
tp_edit([=[    const int dump_now = dump_every > 0 && (long)g_ld_frames >= dump_from &&
                         (dump_n++ % (unsigned)dump_every) == 0;]=] [=[
    int dump_now=0;
    if(dump_every>0 && getenv("TP_GRID_BENCH")){
        unsigned request=cellGcm_flip_request_count();
        if((long)request>=dump_from && request+1!=dump_n &&
           ((request-(unsigned)dump_from)%(unsigned)dump_every==0 ||
            (getenv("TP_DENSE_SCENES") && ((request>=796 && request<=804) ||
             (request>=1096 && request<=1104) || (request>=1596 && request<=1604))))){
            dump_n=request+1;
            dump_now=1;
        }
    } else if(dump_every>0 && (long)g_ld_frames>=dump_from) {
        dump_now=dump_n++%(unsigned)dump_every==0;
    }
]=])
include("${CMAKE_CURRENT_LIST_DIR}/draw_fast.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/texture.cmake")
tp_edit("static u32 g_ld_frames = 0;" "static u32 g_ld_frames = 0;\n#include \"${CMAKE_CURRENT_LIST_DIR}/shader_timing.inc\"")
tp_edit("g.dev->lpVtbl->CreateGraphicsPipelineState(" "tp_make_pipeline(")
tp_edit("static ID3D12PipelineState* get_pso(" "#include \"${CMAKE_CURRENT_LIST_DIR}/shader_prep.inc\"\nstatic ID3D12PipelineState* get_pso(")
tp_edit("    tp_gpu_start();" "    tp_prepare_shaders();\n    tp_gpu_start();")
tp_edit("        g_ld_stats.group_drop_primitive++;" [=[
        g_ld_stats.group_drop_primitive++;
        static int trace_lines=-1;
        if(trace_lines<0)trace_lines=getenv("TP_TRACE_FLUID")!=NULL;
        if(trace_lines && g_ld_frames==2160){
            rsx_dsp_surface sf;
            rsx_dsp_get_surface(&g.rsx,&sf);
            render_state_t rs;
            decode_render_state(&rs);
            fprintf(stderr,"[tp-fluid-lines] prim=%u n=%u dst=%08x size=%ux%u z=%08x mask=%x blend=%u %x/%x\n",
                (u32)prim,dc.n_source_refs,sf.color_offset[0],sf.clip_w,sf.clip_h,sf.zeta_offset,
                rs.color_mask,rs.blend_enable,rs.sf_rgb,rs.df_rgb);
        }
        static int trace_rejected = -1;
        if(trace_rejected<0)trace_rejected=getenv("TP_STALLS")!=NULL;
        if(trace_rejected){
            static unsigned counts[12];
            unsigned count=++counts[(u32)prim<=10?(u32)prim:11];
            if((count&(count-1))==0)
                fprintf(stderr,"[tp-topology] frame=%u primitive=%u groups=%u refs=%u\n",
                        g_ld_frames,(u32)prim,count,dc.n_source_refs);
        }
]=])
include("${CMAKE_CURRENT_LIST_DIR}/pacing.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/packed_depth.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/pose.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/lazy_depth.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/depth_extent.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/srv_reuse.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/bind_reuse.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/vertex_remap.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/constant_upload.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/texture_index.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/vertex_unpack.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/fluid.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/colour_barriers.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/pose_batch.cmake")
tp_edit("    const u32 vtex_mask = vertex_texture_mask();\n    u32 vtex_slots[SRV_TABLE_SIZE];"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/pass_trace.inc\"\n    const u32 vtex_mask = vertex_texture_mask();\n    u32 vtex_slots[SRV_TABLE_SIZE];")
include("${CMAKE_CURRENT_LIST_DIR}/artpack.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/texture_decode.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/liquid_lines.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/draw_descriptors.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/index_reuse.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/texture_equal.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/pso_warm.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/hk_draw_vp.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/hk_shadows.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/hk_drops.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/hk_drops_edge.cmake")
# Only the ordinary single-producer live path can accept bulk uploads.
# The movie compositor and debug layer keep their per-word handshake.
tp_edit("void rsx_live_draw_method(u32 method, u32 arg)\n{" [=[
rsx_dispatch *tp_live_upload_target(void){
    if(!g.ready || g_ld_movie_mode || g_ld_debug_layer_enabled ||
       ld_movie_composite_ui_enabled())return NULL;
    return &g.rsx;
}
void rsx_live_draw_method(u32 method, u32 arg)
{]=])
include("${CMAKE_CURRENT_LIST_DIR}/scene_msaa.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/draw_keys.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/draw_fixed.cmake")
tp_edit("#define SRV_RING_TABLES  4096" [=[static unsigned tp_srv_count=4096u;
#define SRV_RING_TABLES tp_srv_count]=])
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_video.c" "${src}")
tp_variant("${video}/rsx_live_draw.c" "${CMAKE_CURRENT_BINARY_DIR}/tp_video.c" "${video}")
if(TP_EASTERN_RELEASE)
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/tp_video.c" TARGET_DIRECTORY ps3recomp_runtime
                 APPEND PROPERTY COMPILE_DEFINITIONS TP_EASTERN_RELEASE)
endif()
