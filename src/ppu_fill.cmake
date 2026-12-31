# Replace one unit at its original link position. Never edit the local
# translation used for hook verification or change the CPU feature flags.
function(tp_install_fill)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/tp_fill_ppu.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/ppu_fill.py" "${RECOMP_DIR}/ppu_recomp.h"
        "${RECOMP_DIR}/ppu_recomp_012.cpp" "${RECOMP_DIR}/ppu_recomp_013.cpp")
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/ppu_fill.py" "${RECOMP_DIR}" "${output}"
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE unit OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT unit MATCHES "^01[23]$")
        return()
    endif()
    tp_checked_unit("${unit}" "${output}")
endfunction()

function(tp_install_halfwords)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/tp_halfwords.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/ppu_halfword.py" "${RECOMP_DIR}/ppu_recomp_042.cpp")
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/ppu_halfword.py" "${RECOMP_DIR}" "${output}"
        COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE unit OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(unit STREQUAL "042")
        tp_checked_unit("${unit}" "${output}")
    endif()
endfunction()

function(tp_checked_unit unit output)
    set(src "${RECOMP_DIR}/ppu_recomp_${unit}.cpp")
    get_target_property(units ${PORT_TARGET} SOURCES)
    if(NOT "${src}" IN_LIST units)
        return()
    endif()
    get_source_file_property(opts "${src}" COMPILE_OPTIONS)
    if(NOT opts)
        set(opts "")
    endif()
    set_source_files_properties("${output}" PROPERTIES
        INCLUDE_DIRECTORIES "${RECOMP_DIR}" COMPILE_OPTIONS "${opts}")
    string(REPLACE "${src}" "${output}" units "${units}")
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units}")
    message(STATUS "Checked helpers in PPU unit ${unit}")
endfunction()
tp_install_fill()
tp_install_halfwords()
