set(sdl "${CMAKE_CURRENT_LIST_DIR}/../.tools/SDL3-3.4.22")
if(NOT EXISTS "${sdl}/lib/x64/SDL3.dll")
    message(FATAL_ERROR "Run setup-sdl.ps1 before configuring this port")
endif()
set(bridge "${CMAKE_CURRENT_LIST_DIR}/gamepads.cpp")
target_sources(${PORT_TARGET} PRIVATE "${bridge}")
set_source_files_properties("${bridge}" PROPERTIES INCLUDE_DIRECTORIES "${sdl}/include")
target_link_libraries(${PORT_TARGET} PRIVATE "${sdl}/lib/x64/SDL3.lib")
add_custom_command(TARGET ${PORT_TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/lib/x64/SDL3.dll" "$<TARGET_FILE_DIR:${PORT_TARGET}>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl}/LICENSE.txt" "$<TARGET_FILE_DIR:${PORT_TARGET}>/SDL3-LICENSE.txt" VERBATIM)
# Feed the same snapshots into libpad and the short-tap buffer. SDL handles
# XInput internally, so the runtime must not enumerate those devices twice.
set(paddir "${PS3RECOMP_DIR}/libs/input")
file(READ "${paddir}/cellPad.c" src)
# Keep L2 pressure independent of its digital threshold. Only synthesize
# full pressure for a digital L2 press with no analog sample.
tp_edit("data->button[pm[k].off] < 255"
        "(pm[k].off != CELL_PAD_BTN_OFFSET_PRESS_L2 || !hs->trigger_l2) && data->button[pm[k].off] < 255")
tp_edit("    pad_xinput_load();" [=[
    extern int tp_sdl_ready(void);
    extern DWORD WINAPI tp_sdl_read(DWORD,XINPUT_STATE*);
    extern DWORD WINAPI tp_sdl_rumble(DWORD,XINPUT_VIBRATION*);
    if (tp_sdl_ready()) {
        p_xi_get_state=tp_sdl_read;
        p_xi_set_state=tp_sdl_rumble;
    } else pad_xinput_load();
]=])
# Switch the physical device for both directions. Each player owns an
# independent profile and the two selected devices never share a port.
tp_edit("#define PAD_STICK_DEADZONE  7849" [=[
extern unsigned tp_host_slot(unsigned);
extern int tp_stick_zone(void);
extern void tp_host_buttons(XINPUT_STATE*,unsigned);
extern void tp_motor_level(XINPUT_VIBRATION*);
#define PAD_STICK_DEADZONE tp_stick_zone()]=])
tp_edit("p_xi_get_state((DWORD)i, &state)" "p_xi_get_state(tp_host_slot((unsigned)i), &state)")
tp_edit("        XINPUT_GAMEPAD* gp = &state.Gamepad;"
        "        tp_host_buttons(&state,(unsigned)i);\n        XINPUT_GAMEPAD* gp = &state.Gamepad;")
# Return the normal PS3 success status without ever forwarding automated
# motor writes. Apply before both SDL and XInput, including XInput fallback.
tp_edit("    param = GUEST_PTR(param, CellPadActParam*);" [=[
    extern int tp_motor_enabled(void);
    if(!tp_motor_enabled())return CELL_OK;
    param = GUEST_PTR(param, CellPadActParam*);]=])
tp_edit("        if (p_xi_set_state) p_xi_set_state((DWORD)port_no, &vib);" [=[
        if (p_xi_set_state) {
            DWORD physical=tp_host_slot((unsigned)port_no);
            tp_motor_level(&vib);
            p_xi_set_state(physical, &vib);
            if(!tp_motor_enabled() || physical!=tp_host_slot((unsigned)port_no)){
                XINPUT_VIBRATION stop={0};
                p_xi_set_state(physical,&stop);
            }
        }]=])
string(APPEND src [=[
void tp_motors_off(void){
#if PAD_BACKEND_XINPUT
    XINPUT_VIBRATION stop={0};
    if(p_xi_set_state)for(unsigned i=0;i<PAD_MAX_HOST_PORTS;i++)
        if(s_host_state[i].connected)p_xi_set_state(tp_host_slot(i),&stop);
#endif
}
]=])
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_pad.c" "${src}")
tp_variant("${paddir}/cellPad.c" "${CMAKE_CURRENT_BINARY_DIR}/tp_pad.c" "${paddir}")
