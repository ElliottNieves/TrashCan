# One x64 player. SPU images have two CPU variants. The audio decoder is shared.
if(NOT TP_AVX2 OR NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    return()
endif()
set(cpu_dir "${CMAKE_CURRENT_BINARY_DIR}/tp_cpu")
set(cpu_reg "${CMAKE_CURRENT_BINARY_DIR}/generated_spu/spu_workloads.c")
set(cpu_tool "${CMAKE_CURRENT_LIST_DIR}/cpu_sources.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${cpu_tool}" "${cpu_reg}")
execute_process(COMMAND python -B "${cpu_tool}" "${CMAKE_CURRENT_BINARY_DIR}"
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE expected_images OUTPUT_STRIP_TRAILING_WHITESPACE)
if(TP_GRID_SIMD OR TP_EASTERN_RELEASE)
    set(pair_grid_options --sse)
    if(TP_EASTERN_RELEASE)
        list(APPEND pair_grid_options --track-only)
    endif()
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/grid_codegen.py"
        "${CMAKE_CURRENT_BINARY_DIR}/generated_spu" "${cpu_dir}/grid" ${pair_grid_options}
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
endif()

get_target_property(cpu_units ${PORT_TARGET} SOURCES)
if(NOT "${cpu_reg}" IN_LIST cpu_units)
    message(FATAL_ERROR "Review the SPU registry location before building the unified player")
endif()
list(REMOVE_ITEM cpu_units "${cpu_reg}")
set(cpu_images "")
foreach(unit IN LISTS cpu_units)
    set(src "${unit}")
    if(unit MATCHES "/generated_spu/(spu_[0-9a-f]+)/spu_recomp[.]c$")
        set(id "${CMAKE_MATCH_1}")
    elseif(unit MATCHES "/(tp_grid|tp_havok)/(spu_[0-9a-f]+)[.]c$")
        set(id "${CMAKE_MATCH_2}")
        if(CMAKE_MATCH_1 STREQUAL "tp_grid")
            set(src "${cpu_dir}/grid/${id}.c")
        endif()
    elseif(unit MATCHES "/tp_mix/tp_mixer[.]c$")
        set(id "${mix_id}")
    else()
        continue()
    endif()
    if(NOT EXISTS "${cpu_dir}/${id}.h" OR NOT EXISTS "${src}")
        message(FATAL_ERROR "No baseline SPU counterpart for ${unit}")
    endif()
    set(pair "${cpu_dir}/${id}.c")
    file(CONFIGURE OUTPUT "${pair}" CONTENT "#include \"${id}.h\"\n#include \"${src}\"\n" @ONLY)
    set_source_files_properties("${pair}" PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}/generated_spu/${id};${spudir};${CMAKE_CURRENT_LIST_DIR};${CMAKE_CURRENT_BINARY_DIR}/tp_mix"
        COMPILE_DEFINITIONS "TP_SSE_GRID;SPU_USE_DISPATCH_MT;_CRT_SECURE_NO_WARNINGS"
        COMPILE_OPTIONS "-O2;-msse4.1;-mno-avx;-ffp-contract=off;-ffp-model=strict")
    list(APPEND cpu_images "${pair}")
endforeach()
list(REMOVE_DUPLICATES cpu_images)
list(LENGTH cpu_images image_count)
if(NOT image_count EQUAL expected_images)
    message(FATAL_ERROR "Found ${image_count} paired SPU images, expected ${expected_images}")
endif()
set_source_files_properties("${cpu_dir}/register.c" PROPERTIES
    INCLUDE_DIRECTORIES "${spudir};${CMAKE_CURRENT_LIST_DIR}"
    COMPILE_DEFINITIONS SPU_USE_DISPATCH_MT)
set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${cpu_units};${cpu_images};${cpu_dir}/register.c;${CMAKE_CURRENT_LIST_DIR}/cpu_dispatch.cpp")
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/ppu_fast.cpp" APPEND
    PROPERTY COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/cpu_dispatch.h")
# Local store, texture and PPU helper selection occurs outside inner loops.
foreach(unit IN ITEMS tp_job tp_workload tp_video)
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/${unit}.c" TARGET_DIRECTORY ps3recomp_runtime APPEND
        PROPERTY COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/cpu_dispatch.h")
endforeach()
message(STATUS "CPU dispatch: ${image_count} paired SPU images, unified x64 player")
