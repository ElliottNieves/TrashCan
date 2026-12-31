# Retain upstream format negotiation, buffering, mixer, ports and event
# cadence. Only the Windows device lifetime spans consecutive audio sessions.
string(FIND "${src}" "static UINT32               s_wasapi_buf_frames = 0;" tp_backend_start)
string(FIND "${src}" "    hr = device->lpVtbl->Activate(device," tp_backend_end)
if(tp_backend_start LESS 0 OR tp_backend_end LESS_EQUAL tp_backend_start)
    message(FATAL_ERROR "Review WASAPI initialization before changing its lifetime")
endif()
math(EXPR tp_backend_len "${tp_backend_end}-${tp_backend_start}")
string(SUBSTRING "${src}" ${tp_backend_start} ${tp_backend_len} tp_backend_prefix)
tp_edit("${tp_backend_prefix}" [=[static UINT32 s_wasapi_buf_frames = 0;
static int tp_open_endpoint(IMMDevice *device)
{
    HRESULT hr;
]=])
tp_edit([=[    s_wasapi_client->lpVtbl->Start(s_wasapi_client);
    return 0;
}

static void audio_backend_shutdown(void)]=]
[=[    return SUCCEEDED(s_wasapi_client->lpVtbl->Start(s_wasapi_client)) ? 0 : -1;
}

static void tp_close_endpoint(void)]=])
tp_edit("#endif /* AUDIO_BACKEND_WASAPI */"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/audio_device.inc\"\n#endif /* AUDIO_BACKEND_WASAPI */")
tp_edit("    s_wasapi_client->lpVtbl->GetBufferSize(s_wasapi_client, &s_wasapi_buf_frames);"
[=[    if(FAILED(s_wasapi_client->lpVtbl->GetBufferSize(s_wasapi_client,&s_wasapi_buf_frames)) ||
       s_wasapi_buf_frames<CELL_AUDIO_BLOCK_SAMPLES)return -1;]=])

# Serialize only the two lifecycle calls. The mixer still owns the shorter
# port mutex and can finish the last block while Quit waits for it.
tp_edit("s32 cellAudioInit(void)" "static s32 tp_init_audio_session(void)")
tp_edit("s32 cellAudioQuit(void)" "static s32 tp_quit_audio_session(void)")
tp_edit("s32 cellAudioPortOpen(const CellAudioPortParam* param, u32* portNum)"
[=[static SRWLOCK tp_session_lock=SRWLOCK_INIT;
static s32 tp_audio_session(int open) {
    AcquireSRWLockExclusive(&tp_session_lock);
    const s32 result=open?tp_init_audio_session():tp_quit_audio_session();
    ReleaseSRWLockExclusive(&tp_session_lock);
    return result;
}
s32 cellAudioInit(void){return tp_audio_session(1);}
s32 cellAudioQuit(void){return tp_audio_session(0);}

s32 cellAudioPortOpen(const CellAudioPortParam* param, u32* portNum)]=])
tp_edit("static volatile int  s_mix_thread_running = 0;"
        "#include <stdatomic.h>\nstatic _Atomic int s_mix_thread_running = 0;")
tp_edit("static void audio_stop_mix_thread(void)" "static int audio_stop_mix_thread(void)")
tp_edit("        WaitForSingleObject(s_mix_thread, 2000);"
[=[        if(WaitForSingleObject(s_mix_thread,2000)!=WAIT_OBJECT_0){
            fprintf(stderr,"[tp-device] mixer still active, retaining session\n");
            return 0;
        }]=])
tp_edit([=[        s_mix_thread_live = 0;
    }
#endif
}]=]
[=[        s_mix_thread_live = 0;
    }
#endif
    return 1;
}]=])
tp_edit("    audio_stop_mix_thread();" "    if(!audio_stop_mix_thread())return CELL_AUDIO_ERROR_AUDIOSYSTEM;")
tp_edit([=[    ps3_thread_name("audio mix");]=]
[=[    ps3_thread_name("audio mix");
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
    const HRESULT tp_mix_co=CoInitializeEx(NULL,COINIT_MULTITHREADED);
#endif]=])
tp_edit("    tp_port_end();\n    tp_audio_end();"
        "    tp_port_end();\n    tp_audio_end();\n    if(SUCCEEDED(tp_mix_co))CoUninitialize();")
