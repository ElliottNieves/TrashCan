option(TP_GRID_SIMD "Use scoped x86 RZ arithmetic in independent SPU jobs" ON)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    if(TP_AVX2)
        set(grid_options -mavx2 -mfma)
        set(grid_codegen_options "")
    else()
        set(grid_options -msse4.1 -mno-avx -DTP_SSE_GRID)
        set(grid_codegen_options --sse)
    endif()
endif()
if(TP_EASTERN_RELEASE)
    if(TP_GRID_SIMD)
        list(APPEND grid_codegen_options --eastern)
    else()
        list(APPEND grid_codegen_options --track-only)
    endif()
endif()
if((TP_GRID_SIMD OR TP_EASTERN_RELEASE) AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    set(grid_dir "${CMAKE_CURRENT_BINARY_DIR}/generated_spu")
    set(script "${CMAKE_CURRENT_LIST_DIR}/grid_codegen.py")
    # Generate the same guest arithmetic for the fallback CPU image.
    set(pair_grid_options ${grid_codegen_options} --sse)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/worker_codegen.py" "${CMAKE_CURRENT_LIST_DIR}/hk_vertex_head.py"
        "${CMAKE_CURRENT_LIST_DIR}/worker_8558.py" "${CMAKE_CURRENT_LIST_DIR}/worker_8254.py"
        "${CMAKE_CURRENT_LIST_DIR}/worker_6a8c.py" "${CMAKE_CURRENT_LIST_DIR}/worker_396c.py"
        "${CMAKE_CURRENT_LIST_DIR}/water_codegen.py" "${CMAKE_CURRENT_LIST_DIR}/grid_interior.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${script}" "${CMAKE_CURRENT_LIST_DIR}/jobs.json" "${CMAKE_CURRENT_LIST_DIR}/parallel.inc")
    execute_process(COMMAND python "${script}" "${grid_dir}" ${grid_codegen_options}
                    COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE grid_ids OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REPLACE "\n" ";" grid_ids "${grid_ids}")
    get_target_property(grid_sources ${PORT_TARGET} SOURCES)
    foreach(id IN LISTS grid_ids)
        set(orig "${grid_dir}/${id}/spu_recomp.c")
        set(clone "${CMAKE_CURRENT_BINARY_DIR}/tp_grid/${id}.c")
        list(FIND grid_sources "${orig}" idx)
        if(idx EQUAL -1)
            message(FATAL_ERROR "Cannot locate generated SPU source for ${id}")
        endif()
        list(REMOVE_AT grid_sources ${idx})
        list(INSERT grid_sources ${idx} "${clone}")
        set_source_files_properties("${clone}" PROPERTIES
            INCLUDE_DIRECTORIES "${grid_dir}/${id};${spudir};${CMAKE_CURRENT_LIST_DIR}"
            COMPILE_DEFINITIONS SPU_USE_DISPATCH_MT
            COMPILE_OPTIONS "-O2;${grid_options};-ffp-contract=off;-ffp-model=strict")
    endforeach()
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${grid_sources}")
endif()
