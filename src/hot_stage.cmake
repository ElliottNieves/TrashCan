# The late-stage profile also spends time in this translation unit.
# Use the same local permutation and guarded vector helpers as unit 001.
option(TP_STAGE_VECTORS "Inline the profiled stage vector routine" ON)
if(TP_STAGE_VECTORS AND TP_AVX2 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(original "${RECOMP_DIR}/ppu_recomp_027.cpp")
    set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_stage_vectors.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" src)
    include("${CMAKE_CURRENT_LIST_DIR}/ppu_hot.cmake")
    file(WRITE "${local}" "${src}")
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/ppu_permute.py" "${local}" 027
                    COMMAND_ERROR_IS_FATAL ANY)
    get_target_property(units ${PORT_TARGET} SOURCES)
    if(NOT "${original}" IN_LIST units)
        message(FATAL_ERROR "Review generated PPU unit 027")
    endif()
    list(REMOVE_ITEM units "${original}")
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
    set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}"
        COMPILE_OPTIONS "-w;-include;${CMAKE_CURRENT_LIST_DIR}/ppu_fast.h")
endif()
