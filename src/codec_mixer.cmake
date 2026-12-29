# Include after grid.cmake, while preparing the target's lifted SPU sources.
include("${CMAKE_CURRENT_LIST_DIR}/native_atrac.cmake")
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    set(mix_dir "${CMAKE_CURRENT_BINARY_DIR}/generated_spu")
    set(mix_out "${CMAKE_CURRENT_BINARY_DIR}/tp_mix")
    set(mix_gen "${CMAKE_CURRENT_LIST_DIR}/codec_mixer.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mix_gen}")
    execute_process(COMMAND python -B "${mix_gen}" "${mix_dir}" "${mix_out}"
        RESULT_VARIABLE mix_status OUTPUT_VARIABLE mix_id OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_VARIABLE mix_error)
    if(mix_status EQUAL 0)
        set(mix_orig "${mix_dir}/${mix_id}/spu_recomp.c")
        set(mix_clone "${mix_out}/tp_mixer.c")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mix_orig}")
        get_target_property(mix_sources ${PORT_TARGET} SOURCES)
        list(FIND mix_sources "${mix_orig}" mix_idx)
        if(mix_idx EQUAL -1)
            message(FATAL_ERROR "Cannot locate generated mixer SPU source for ${mix_id}")
        endif()
        list(REMOVE_AT mix_sources ${mix_idx})
        list(INSERT mix_sources ${mix_idx} "${mix_clone}")
        set_source_files_properties("${mix_clone}" PROPERTIES
            INCLUDE_DIRECTORIES "${mix_dir}/${mix_id};${spudir};${CMAKE_CURRENT_LIST_DIR};${mix_out}"
            COMPILE_DEFINITIONS SPU_USE_DISPATCH_MT
            COMPILE_OPTIONS "-O2;${grid_options};-ffp-contract=off;-ffp-model=strict")
        set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${mix_sources}")
    else()
        message(FATAL_ERROR "Cannot bind the native audio mixer. ${mix_error}")
    endif()
else()
    message(FATAL_ERROR "The native mixer needs the portable Clang toolchain")
endif()
