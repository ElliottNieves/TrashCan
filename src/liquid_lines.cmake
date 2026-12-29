# Include late in resolution.cmake. For an isolated staging tree run
# cmake -DTP_LINE_STAGE=build-probe/tp_video.c -P probe/liquid_lines.cmake
if(CMAKE_SCRIPT_MODE_FILE)
    if(NOT TP_LINE_STAGE OR NOT EXISTS "${TP_LINE_STAGE}")
        message(FATAL_ERROR "Set TP_LINE_STAGE to an existing generated renderer")
    endif()
    file(READ "${TP_LINE_STAGE}" src)
    function(tp_edit before after)
        string(FIND "${src}" "${before}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Review generated line draw hook: ${before}")
        endif()
        string(REPLACE "${before}" "${after}" src "${src}")
        set(src "${src}" PARENT_SCOPE)
    endfunction()
endif()
string(FIND "${src}" "    const u32 prim = g.rsx.current_primitive == 10u" tp_kinshi_const)
if(NOT tp_kinshi_const LESS 0)
    tp_edit("    const u32 prim = g.rsx.current_primitive == 10u" "    u32 prim = g.rsx.current_primitive == 10u")
endif()
string(FIND "${src}" "liquid_lines.inc" tp_kinshi_done)
if(tp_kinshi_done LESS 0)
    tp_edit("#define PRIM_TRIANGLES       5" "#include \"${CMAKE_CURRENT_LIST_DIR}/kinshi_motion.h\"\n#define PRIM_TRIANGLES       5")
    set(tp_kinshi_before "    if (!rsx_vertex_topology_plan(prim, dc.refs_remapped, &indexed)) {")
    tp_edit("${tp_kinshi_before}" "#include \"${CMAKE_CURRENT_LIST_DIR}/liquid_lines.inc\"\n${tp_kinshi_before}")
    tp_edit("    u32 n_tri = indexed" "    u32 n_tri = tp_kinshi_count ? tp_kinshi_count : indexed")
    tp_edit("    const void* vertex_data = ld_vertex_compact_payload()"
            "    const void* vertex_data = tp_kinshi_count ? (const void*)tp_kinshi_vertices : ld_vertex_compact_payload()")
    tp_edit("    if(tp_water_part_id>=0)tp_water_trace_end(target,(unsigned)tp_water_part_id);" [=[
    if(tp_kinshi_count){
        static unsigned submits;
        ++submits;
        if(!(submits&(submits-1)))fprintf(stderr,"[tp-kinshi] submitted=%u frame=%u segments=%u\n",submits,g_ld_frames,tp_kinshi_count/6);
    }
    if(tp_water_part_id>=0)tp_water_trace_end(target,(unsigned)tp_water_part_id);]=])
endif()
string(FIND "${src}" "liquid_lines_query.inc" tp_kinshi_query_done)
if(tp_kinshi_query_done LESS 0)
    tp_edit("#include \"${CMAKE_CURRENT_LIST_DIR}/water_trace.inc\"" "#include \"${CMAKE_CURRENT_LIST_DIR}/water_trace.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/liquid_lines_query.inc\"")
    tp_edit("    if(tp_water_trace.pending)tp_water_trace_finish();" "    if(tp_water_trace.pending)tp_water_trace_finish();\n    if(tp_kinshi_query.pending)tp_kinshi_finish();")
    tp_edit("    tp_water_trace_close();" "    tp_water_trace_close();\n    tp_kinshi_close();")
    tp_edit("    int tp_water_part_id = tp_water_trace.mode" "    int tp_kinshi_measuring = tp_kinshi_count && tp_kinshi_begin();\n    int tp_water_part_id = tp_water_trace.mode")
    tp_edit("        static unsigned submits;\n        ++submits;" "        if(tp_kinshi_measuring)tp_kinshi_end(tp_kinshi_count/6,g_ld_frames);\n        static unsigned submits;\n        ++submits;")
endif()
if(CMAKE_SCRIPT_MODE_FILE)
    file(WRITE "${TP_LINE_STAGE}" "${src}")
endif()
