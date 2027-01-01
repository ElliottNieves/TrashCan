option(TP_HAVOK_TASKS "Compile reviewed regional collision and integration paths" ON)
if(TP_HAVOK_TASKS AND TP_GRID_SIMD AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    set(hk_dir "${CMAKE_CURRENT_BINARY_DIR}/generated_spu")
    if(TP_EASTERN_RELEASE)
        set(hk_mode --production-east)
        set(hk_ids
            spu_aa55af02edf070135f3bf8ff5e837863eeaf549350ecd1f1ab8565672ba86fb5
            spu_85e0f9afa98144475c9cb3eb2797b0658b85beb3eba5c05b139facddc5d0d8ba)
    else()
        set(hk_mode --production)
        set(hk_ids
            spu_0c92bb8e4e17483b25fb0eec8c09951cb088ee2ca76d5c32e7beb0c4f81209b1
            spu_1c94b2612b424d7d89834d824543d9fa761218b439efdefe2936670712ddefa7)
    endif()
    foreach(script IN ITEMS hk_blocks havok_ack hk_collision_loops hk_collision_axes havok_codegen havok_scan)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/${script}.py")
    endforeach()
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/hk_blocks.py" ${hk_mode} "${CMAKE_CURRENT_BINARY_DIR}"
                    COMMAND_ERROR_IS_FATAL ANY)
    get_target_property(hk_sources ${PORT_TARGET} SOURCES)
    list(GET hk_ids 0 hk_collide)
    foreach(id IN LISTS hk_ids)
        set(orig "${hk_dir}/${id}/spu_recomp.c")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${orig}")
        set(clone "${CMAKE_CURRENT_BINARY_DIR}/tp_havok/${id}.c")
        list(FIND hk_sources "${orig}" idx)
        if(idx EQUAL -1)
            message(FATAL_ERROR "Review changed Havok SPU source for ${id}")
        endif()
        list(REMOVE_AT hk_sources ${idx})
        list(INSERT hk_sources ${idx} "${clone}")
        if(TP_EASTERN_RELEASE AND NOT id STREQUAL hk_collide)
            # The eastern integration task still uses its original flags.
            get_source_file_property(hk_flags "${orig}" COMPILE_OPTIONS)
            if(NOT hk_flags)
                set(hk_flags "")
            endif()
        else()
            set(hk_flags "-O2;${grid_options};-ffp-contract=off;-ffp-model=strict")
        endif()
        set_source_files_properties("${clone}" PROPERTIES
            INCLUDE_DIRECTORIES "${hk_dir}/${id};${spudir};${CMAKE_CURRENT_LIST_DIR}"
            COMPILE_DEFINITIONS "SPU_USE_DISPATCH_MT;_CRT_SECURE_NO_WARNINGS"
            COMPILE_OPTIONS "${hk_flags}")
    endforeach()
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${hk_sources}")
endif()
