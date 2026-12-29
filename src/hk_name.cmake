# Keep the original input and use a checked copy at this one direct edge.
# Other users of the trampoline, including indirect calls, are unchanged.
option(TP_DIRECT_NAME "Direct PPU comparison calls in the object lookup" ON)
if(TP_DIRECT_NAME AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(original "${RECOMP_DIR}/ppu_recomp_007.cpp")
    set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_lookup.cpp")
    set(script "${CMAKE_CURRENT_LIST_DIR}/hk_name_call.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${script}" "${original}" "${RECOMP_DIR}/ppu_recomp_012.cpp" "${RECOMP_DIR}/ppu_recomp_013.cpp")
    execute_process(COMMAND python -B "${script}" --release "${local}" COMMAND_ERROR_IS_FATAL ANY)
    get_target_property(units ${PORT_TARGET} SOURCES)
    if(NOT "${original}" IN_LIST units)
        message(FATAL_ERROR "Review PPU unit 007 before applying the direct name call")
    endif()
    list(REMOVE_ITEM units "${original}")
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
    set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}"
        COMPILE_OPTIONS "-w")
    # Match delivery.cmake. The fused PPU helpers only exist in the AVX2 build.
    if(TP_AVX2)
        set_property(SOURCE "${local}" APPEND PROPERTY COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/ppu_fast.h")
    endif()
endif()
