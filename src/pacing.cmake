# Only the display copy is redirected. Keep the original render fence and guest events.
target_sources(${PORT_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/pacer.cpp")
target_link_libraries(${PORT_TARGET} PRIVATE d3dcompiler)
tp_edit("static u32 g_ld_frames = 0;" [=[
static u32 g_ld_frames = 0;
extern void tp_output_extent(unsigned*,unsigned*);
extern int tp_pace_init(void*,void*,void*,unsigned,unsigned);
extern void *tp_pace_surface(unsigned);
extern long tp_pace_publish(void);
extern void tp_pace_stop(void);
]=])
# Only the swap chain changes shape. Guest surfaces and snapshots stay 16:9.
tp_edit("scd.Height = height * tp_scale;" "scd.Height = height * tp_scale;\n    tp_output_extent(&scd.Width,&scd.Height);\n    tp_set_shape(scd.Width,scd.Height);")
tp_edit([=[    ID3D12Resource* srcimg = presented_surface->tex;
    const u32 bbi = g.swap->lpVtbl->GetCurrentBackBufferIndex(g.swap);
    ID3D12Resource* bb = g.backbuf[bbi];]=] [=[    ID3D12Resource* srcimg = presented_surface->tex;
    ID3D12Resource* snapshot = tp_pace_surface(cellGcm_flip_request_count());
    ID3D12Resource* bb = snapshot ? snapshot : g.backbuf[g.swap->lpVtbl->GetCurrentBackBufferIndex(g.swap)];]=])
tp_edit([=[    ld_flush(LD_FLUSH_PRESENT);

    {
        LONGLONG tp_present=tp_gpu.enabled?tp_clock_now():0;
        const HRESULT present_hr = g.swap->lpVtbl->Present(g.swap, 1, 0);]=] [=[    ld_flush(LD_FLUSH_PRESENT);

    {
        LONGLONG tp_present=tp_gpu.enabled?tp_clock_now():0;
        const HRESULT present_hr = snapshot ? tp_pace_publish() : g.swap->lpVtbl->Present(g.swap, 1, 0);]=])
tp_edit("void rsx_live_draw_shutdown(void)\n{" "void rsx_live_draw_shutdown(void)\n{\n    tp_pace_stop();")
# The independent software movie presenter must never share the chain concurrently.
tp_edit("void rsx_live_draw_present_rgba(const uint8_t* rgba, u32 w, u32 h)\n{" "void rsx_live_draw_present_rgba(const uint8_t* rgba, u32 w, u32 h)\n{\n    tp_pace_stop();")
