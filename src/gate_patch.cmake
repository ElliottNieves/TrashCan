# Include immediately after delivery.cmake. TP_GATE_PATCH_BUILD=1 at
# configure time creates a diagnostic binary. TP_GATE_PATCH=1 is a separate
# runtime switch, limited to controller replays. cmake -P validates all
# generated anchors against a normal build without writing to the tree.
if(CMAKE_SCRIPT_MODE_FILE)
    cmake_minimum_required(VERSION 3.22)
    get_filename_component(tp_gp_build "${CMAKE_CURRENT_LIST_DIR}/../build-probe" ABSOLUTE)
elseif(NOT "$ENV{TP_GATE_PATCH_BUILD}" STREQUAL "1")
    return()
else()
    set(tp_gp_build "${CMAKE_CURRENT_BINARY_DIR}")
endif()

function(tp_gp_edit before after)
    string(FIND "${src}" "${before}" first)
    string(FIND "${src}" "${before}" last REVERSE)
    if(first LESS 0 OR NOT first EQUAL last)
        message(FATAL_ERROR "Review missing or ambiguous gate observation anchor: ${before}")
    endif()
    string(REPLACE "${before}" "${after}" src "${src}")
    set(src "${src}" PARENT_SCOPE)
endfunction()

function(tp_gp_attach)
    set(gcm "${tp_gp_build}/tp_gcm.c")
    set(loader "${tp_gp_build}/tp_ppu_loader.cpp")
    file(READ "${gcm}" src)
    string(FIND "${src}" "gate_patch.inc" previous)
    if(NOT previous EQUAL -1)
        message(FATAL_ERROR "Gate hooks already present. Validate against normal generated sources.")
    endif()
    set(at "static __declspec(thread) int tp_park_mode = -1;")
    tp_gp_edit("${at}" "${at}\n#include \"${CMAKE_CURRENT_LIST_DIR}/gate_patch.inc\"")
    set(at [=[getenv("TP_STALLS") || getenv("TP_PATCH_WAKE") || getenv("TP_TAIL_WAKE")]=])
    tp_gp_edit("${at}" "${at} || tp_gp_mode()")
    set(at "        if(time)tp_record(time,28,watch,tp_dispatch_bin,size);")
    tp_gp_edit("${at}" "${at}\n        if(tp_gp_mode())tp_gp_cover(&tp_gp,tp_dispatch_bin,watch,ea,size);")
    set(at "            atomic_store_explicit(&tp_park_ea,0,memory_order_release);")
    tp_gp_edit("${at}" "            if(tp_gp_mode())tp_gp_resume(&tp_gp);\n${at}")
    set(at "                          atomic_store_explicit(&tp_park_ea,ea,memory_order_release);")
    tp_gp_edit("${at}" "                          if(tp_gp_mode())tp_gp_park(&tp_gp,ea);\n${at}")
    set(at [=[    HANDLE ev = on ? (HANDLE)cellGcm_fifo_kick_event() : NULL;
    if (ev) WaitForSingleObject(ev, ms);
    else    Sleep(ms);]=])
    tp_gp_edit("${at}" [=[    HANDLE ev = on ? (HANDLE)cellGcm_fifo_kick_event() : NULL;
    const int tp_gp_waiting=ev && ms && tp_fifo_parked && tp_gp_mode();
    if(tp_gp_waiting)tp_gp_enter_idle(&tp_gp);
    if (ev) WaitForSingleObject(ev, ms);
    else    Sleep(ms);
    if(tp_gp_waiting)tp_gp_leave_idle(&tp_gp);]=])
    set(gcm_src "${src}")
    file(READ "${loader}" src)
    set(at "    if(num==141 && ctx->lr==0x72420 && ctx->gpr[3]==50)tp_gate_wait();")
    tp_gp_edit("${at}" [=[    if(num==141 && ctx->lr==0x72420 && ctx->gpr[3]==50){
        tp_gate_wait();
        tp_gate_patch_poll();
    }]=])
    if(NOT CMAKE_SCRIPT_MODE_FILE)
        file(WRITE "${gcm}" "${gcm_src}")
        file(WRITE "${loader}" "extern \"C\" void tp_gate_patch_poll(void);\n${src}")
    endif()
    message(STATUS "Verified 0x72420 poll and GCM reader handoff anchors")
endfunction()
tp_gp_attach()
