"""Simulate the shared output lifecycle without touching a real endpoint."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires Windows kit tools")
class AudioDevice(unittest.TestCase):
    def test_switch_invalidation_and_recovery(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)/"test.c"
            source.write_text(FIXTURE, encoding="ascii")
            exe=source.with_suffix(".exe")
            subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2","-I",ROOT/"src",
                            source,"-o",exe,"-lole32"], check=True)
            env=os.environ.copy()
            env.pop("TP_REOPEN_AUDIO",None)
            subprocess.run([exe],check=True,timeout=6,env=env,stderr=subprocess.PIPE)


FIXTURE = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <assert.h>
#include <stdio.h>
static int opens,closes,starts,stops,resets,fail_start,fail_reset,missing,changed;
static DWORD owner;
static IAudioClient *s_wasapi_client;
static int s_wasapi_render;
static HANDLE s_wasapi_event;
static UINT32 s_wasapi_buf_frames;
static HRESULT WINAPI start(IAudioClient *p){
    assert(owner==GetCurrentThreadId()); ++starts; return fail_start?E_FAIL:S_OK;
}
static HRESULT WINAPI stop(IAudioClient *p){
    assert(owner==GetCurrentThreadId()); ++stops; return S_OK;
}
static HRESULT WINAPI reset(IAudioClient *p){
    assert(owner==GetCurrentThreadId()); ++resets; return fail_reset?E_FAIL:S_OK;
}
static IAudioClientVtbl audio={.Start=start,.Stop=stop,.Reset=reset};
static IAudioClient client={&audio};
static ULONG WINAPI drop(IMMDevice *p){return 1;}
static HRESULT WINAPI get_id(IMMDevice *p,LPWSTR *id){
    *id=CoTaskMemAlloc(2*sizeof(wchar_t));
    (*id)[0]=changed?'b':'a'; (*id)[1]=0; return S_OK;
}
static IMMDeviceVtbl vt={.Release=drop,.GetId=get_id};
static IMMDevice device={&vt};
static ULONG WINAPI release_enum(IMMDeviceEnumerator *p){return 1;}
static HRESULT WINAPI find(IMMDeviceEnumerator *p,EDataFlow flow,ERole role,IMMDevice **out){
    assert(flow==eRender && role==eConsole);
    if(missing)return E_FAIL;
    *out=&device;
    return S_OK;
}
static IMMDeviceEnumeratorVtbl et={.Release=release_enum,.GetDefaultAudioEndpoint=find};
static IMMDeviceEnumerator devices={&et};
#define CoCreateInstance(a,b,c,d,e) ((enumerator=&devices),S_OK)
static int tp_open_endpoint(IMMDevice *p){
    assert(!s_wasapi_client && p==&device);
    owner=GetCurrentThreadId();
    ++opens;s_wasapi_client=&client;s_wasapi_render=1;
    s_wasapi_event=CreateEventW(NULL,FALSE,TRUE,NULL);
    s_wasapi_buf_frames=2880;
    return 0;
}
static void tp_close_endpoint(void){
    if(!s_wasapi_client)return;
    assert(owner==GetCurrentThreadId());
    ++closes;CloseHandle(s_wasapi_event);s_wasapi_event=NULL;
    s_wasapi_client=NULL;s_wasapi_render=0;
}
#include "audio_device.inc"
int main(void){
    assert(audio_backend_init()==0);
    audio_backend_shutdown();
    assert(stops==1 && resets==1 && !closes);
    assert(WaitForSingleObject(s_wasapi_event,0)==WAIT_TIMEOUT);
    assert(audio_backend_init()==0 && starts==1 && opens==1);
    audio_backend_shutdown();
    changed=1;
    assert(audio_backend_init()==0 && opens==2 && closes==1 && starts==1);
    audio_backend_shutdown();
    fail_start=1;
    assert(audio_backend_init()==0 && opens==3 && closes==2 && starts==2);
    fail_reset=1;
    audio_backend_shutdown();
    assert(closes==3 && !s_wasapi_buf_frames && !tp_device.running);
    fail_start=fail_reset=0;
    assert(audio_backend_init()==0 && opens==4);
    audio_backend_shutdown();
    missing=1;
    assert(audio_backend_init()<0 && closes==4 && !s_wasapi_client);
    audio_backend_shutdown();
    missing=0;
    assert(audio_backend_init()==0 && opens==5);
    _putenv_s("TP_REOPEN_AUDIO","1");
    audio_backend_shutdown();
    assert(closes==5 && !tp_device.running);
    return 0;
}
"""
