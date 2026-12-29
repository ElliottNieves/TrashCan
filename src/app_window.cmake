if(NOT WIN32)
    return()
endif()
enable_language(RC)
get_filename_component(icon_source "${CMAKE_CURRENT_LIST_DIR}/trashcan.png" ABSOLUTE)
set(icon_file "${CMAKE_CURRENT_BINARY_DIR}/trashcan.ico")
add_custom_command(OUTPUT "${icon_file}"
    COMMAND powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "${CMAKE_CURRENT_LIST_DIR}/app_icon.ps1" "${icon_source}" "${icon_file}"
    DEPENDS "${CMAKE_CURRENT_LIST_DIR}/app_icon.ps1" "${icon_source}" VERBATIM)
set(rc_file "${CMAKE_CURRENT_BINARY_DIR}/tp_app.rc")
configure_file("${CMAKE_CURRENT_LIST_DIR}/app.rc.in" "${rc_file}" @ONLY)
set_source_files_properties("${rc_file}" PROPERTIES OBJECT_DEPENDS "${icon_file}")
target_sources(${PORT_TARGET} PRIVATE "${rc_file}")

# Both the live renderer and the alternate D3D12 backend own a window.
# Keep the counters in the diagnostic logs and the game's caption constant.
foreach(kind IN ITEMS null d3d12)
    set(backend "${PS3RECOMP_DIR}/libs/video/rsx_${kind}_backend.c")
    file(READ "${backend}" src)
    tp_edit("    RegisterClassExA(&wc);" [=[
    wc.hIcon = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(101), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    wc.hIconSm = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(101), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    RegisterClassExA(&wc);]=])
    if(kind STREQUAL "null")
        tp_edit([=[        title ? title : "ps3recomp",]=] [=[        "TrashCan",]=])
        string(FIND "${src}" "    /* RPCS3-style caption," first)
        string(FIND "${src}" "    return s_state.window_closed ? -1 : 0;" last)
    else()
        tp_edit([=[        title ? title : "ps3recomp (D3D12)",]=] [=[        "TrashCan",]=])
        string(FIND "${src}" "    /* RPCS3-style titlebar stats," first)
        string(FIND "${src}" "    }\n}\n\n/* ---------------------------------------------------------------------------\n * RSX backend callbacks" last)
        if(NOT last EQUAL -1)
            math(EXPR last "${last}+6")
        endif()
    endif()
    if(first LESS 0 OR last LESS_EQUAL first)
        message(FATAL_ERROR "Review caption refresh in ${backend}")
    endif()
    string(SUBSTRING "${src}" 0 ${first} before_caption)
    string(SUBSTRING "${src}" ${last} -1 after_caption)
    set(local_backend "${CMAKE_CURRENT_BINARY_DIR}/tp_${kind}_backend.c")
    file(WRITE "${local_backend}" "${before_caption}${after_caption}")
    tp_variant("${backend}" "${local_backend}" "${PS3RECOMP_DIR}/libs/video")
endforeach()
