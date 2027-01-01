set(audio_dir "${PS3RECOMP_DIR}/libs/audio")
target_sources(${PORT_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/audio_volume.c")
set(audio_local "${CMAKE_CURRENT_BINARY_DIR}/tp_audio.c")
file(READ "${audio_dir}/cellAudio.c" src)
tp_edit("static void audio_mix_one_block(void)" "#include \"${CMAKE_CURRENT_LIST_DIR}/audio_clock.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/audio_port_trace.inc\"\nstatic void audio_mix_one_block(void)")
tp_edit("        float* src = port->buffer + block_offset;" [=[        float* src = port->buffer + block_offset;
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
        if(tp_port_log)tp_port_read_begin(p,(u32)port->port_addr+4u*block_offset,
            CELL_AUDIO_BLOCK_SAMPLES*nch*4u,port->read_index);
#endif]=])
tp_edit("        memset(src, 0, CELL_AUDIO_BLOCK_SAMPLES * nch * sizeof(float));" [=[
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
        if(tp_port_log)QueryPerformanceCounter(&tp_port_read[p].end);
#endif
        memset(src, 0, CELL_AUDIO_BLOCK_SAMPLES * nch * sizeof(float));
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
        if(tp_port_log)QueryPerformanceCounter(&tp_port_read[p].clear);
#endif]=])
tp_edit("    /* Clip to [-1.0, 1.0] */" [=[
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
    if(tp_audio.log || tp_audio.gain!=1.0f){
        tp_audio_peak=0.0f;tp_audio_over=0;
        for(u32 i=0;i<CELL_AUDIO_BLOCK_SAMPLES*2;i++){
            float a=fabsf(s_mix_buffer[i]);
            if(a>tp_audio_peak)tp_audio_peak=a;
            tp_audio_over+=(a>1.0f);
            s_mix_buffer[i]*=tp_audio.gain;
        }
    }
    if(tp_audio.guard){
        if(tp_audio.legacy_peaks)tp_audio_peak_guard(s_mix_buffer,CELL_AUDIO_BLOCK_SAMPLES);
        else tp_limit_stereo(&tp_audio.limiter,s_mix_buffer,CELL_AUDIO_BLOCK_SAMPLES);
    }
#endif
    /* Clip to [-1.0, 1.0] */
]=])
tp_edit([=[        if (s_mix_buffer[i] < -1.0f) s_mix_buffer[i] = -1.0f;
    }]=] [=[        if (s_mix_buffer[i] < -1.0f) s_mix_buffer[i] = -1.0f;
    }
    tp_audio_master(s_mix_buffer,CELL_AUDIO_BLOCK_SAMPLES);]=])
tp_edit("    unsigned long long blocks = 0;\n    while (s_mix_thread_running) {" [=[    unsigned long long blocks = 0;
#if AUDIO_BACKEND_WASAPI
    tp_audio_begin();
    tp_port_begin();
#endif
    ULONGLONG t0=0;
    unsigned n=0,z=0;
    unsigned long long d0=g_audio_dropped,u0=g_audio_underruns;
    memset(g_audio_holes,0,sizeof(g_audio_holes));
    while (s_mix_thread_running) {]=])
tp_edit("        /* Device queue under half a block:" "        if(tp_audio_defer(room))continue;\n        /* Device queue under half a block:")
tp_edit("        /* Notify event queues */\n        audio_notify_event_queues();\n    }\n\n    printf(\"[cellAudio] Mixing thread stopped" [=[        /* Notify event queues */
        audio_notify_event_queues();
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
        tp_audio_note(blocks,room);
        if(tp_port_log)tp_port_drain(blocks);
#endif
    }
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
    tp_port_end();
    tp_audio_end();
#endif

    printf("[cellAudio] Mixing thread stopped]=])
# A restarted game mixer has no output obligation during the stopped
# period. Reset only counters and reporting state, never the guest clock.
tp_edit("if (on) { static ULONGLONG t0; static unsigned n, z; static unsigned long long d0, u0;" "if (on) {")
tp_edit("static u32 prev_nz[CELL_AUDIO_PORT_MAX];" "static _Thread_local u32 prev_nz[CELL_AUDIO_PORT_MAX];")
include("${CMAKE_CURRENT_LIST_DIR}/audio_device.cmake")
file(WRITE "${audio_local}" "${src}")
tp_variant("${audio_dir}/cellAudio.c" "${audio_local}" "${audio_dir}")
# Observe actual transfers in the local MFC variant from fast.cmake.
set(audio_dma "${CMAKE_CURRENT_BINARY_DIR}/tp_dma.h")
file(READ "${audio_dma}" src)
tp_edit("    } else if (mfc_is_put(cmd)) {\n        /* PUT: local store -> main memory." [=[
    } else if (mfc_is_put(cmd)) {
        extern long long tp_port_put_begin(void);
        long long tp_put_start=((uint32_t)ea>>24)==0x58u ? tp_port_put_begin() : 0;
        /* PUT: local store -> main memory.]=])
tp_edit("        /* Tell whoever is listening where this PUT landed." [=[
        if(tp_put_start){
            extern void tp_port_put_done(long long,uint32_t,uint32_t,const uint8_t*,unsigned,unsigned);
            tp_port_put_done(tp_put_start,(uint32_t)ea,size,ls_ptr,(unsigned)spu->image_id,(unsigned)spu->pc);
        }
        /* Tell whoever is listening where this PUT landed.]=])
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND WIN32)
    include("${CMAKE_CURRENT_LIST_DIR}/hk_get.cmake")
endif()
file(WRITE "${audio_dma}" "${src}")
