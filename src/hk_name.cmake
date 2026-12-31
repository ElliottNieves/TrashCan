# All three edges are checked against the local translation. If any one
# differs, continue with the unmodified PPU unit.
option(TP_DIRECT_NAME "Direct PPU comparison calls in the object lookup" ON)
if(TP_DIRECT_NAME AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_lookup.cpp")
    set(script "${CMAKE_CURRENT_LIST_DIR}/hk_name_call.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${script}" "${CMAKE_CURRENT_LIST_DIR}/ppu_fill.py" "${RECOMP_DIR}/ppu_recomp.h")
    foreach(unit 007 008 012 013 014)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${RECOMP_DIR}/ppu_recomp_${unit}.cpp")
    endforeach()
    execute_process(COMMAND python -B "${script}" "${RECOMP_DIR}" "${local}"
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE found OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(found MATCHES "^00[78]$")
        tp_checked_unit("${found}" "${local}")
    endif()
endif()
