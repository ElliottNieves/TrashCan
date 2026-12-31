/* The game quits and reinitializes its mixer across menu and stage loads.
 * Keep only a stopped, emptied shared stream between nearby sessions. All
 * guest state and the mixing thread still end at each cellAudioQuit.
 * Opening, stopping, resetting and releasing the COM objects are confined
 * to one owner thread. It sleeps during mixing and exits after a short gap. */
static struct {
    SRWLOCK lock;
    CONDITION_VARIABLE wake;
    int running,request,result,parked;
    LPWSTR endpoint;
} tp_device={SRWLOCK_INIT,CONDITION_VARIABLE_INIT,0,0,0,0,NULL};

static void tp_audio_release(void){
    tp_close_endpoint();
    CoTaskMemFree(tp_device.endpoint);
    tp_device.endpoint=NULL;
    tp_device.parked=0;
    s_wasapi_buf_frames=0;
}

static int tp_audio_open(void){
    IMMDeviceEnumerator *enumerator=NULL;
    IMMDevice *device=NULL;
    HRESULT hr=CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,
        &IID_IMMDeviceEnumerator,(void**)&enumerator);
    if(SUCCEEDED(hr)){
        hr=enumerator->lpVtbl->GetDefaultAudioEndpoint(enumerator,eRender,eConsole,&device);
        enumerator->lpVtbl->Release(enumerator);
    }
    if(FAILED(hr)){
        tp_audio_release();
        return -1;
    }
    LPWSTR id=NULL;
    if(FAILED(device->lpVtbl->GetId(device,&id)))id=NULL;
    if(tp_device.parked && id && tp_device.endpoint && !wcscmp(id,tp_device.endpoint)
       && SUCCEEDED(s_wasapi_client->lpVtbl->Start(s_wasapi_client))){
        device->lpVtbl->Release(device);
        CoTaskMemFree(id);
        tp_device.parked=0;
        return 1;
    }
    tp_audio_release();
    tp_device.endpoint=id;
    /* The original open path consumes the endpoint reference. */
    if(tp_open_endpoint(device)<0){
        tp_audio_release();
        return -1;
    }
    return 0;
}

static int tp_audio_park(void){
    if(tp_device.endpoint && s_wasapi_client && s_wasapi_render &&
       !getenv("TP_REOPEN_AUDIO") &&
       SUCCEEDED(s_wasapi_client->lpVtbl->Stop(s_wasapi_client)) &&
       SUCCEEDED(s_wasapi_client->lpVtbl->Reset(s_wasapi_client)) &&
       (!s_wasapi_event || ResetEvent(s_wasapi_event))){
        tp_device.parked=1;
        return 1;
    }
    tp_audio_release();
    return 0;
}

static unsigned __stdcall tp_audio_owner(void *arg){
    (void)arg;
    const HRESULT co=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    AcquireSRWLockExclusive(&tp_device.lock);
    for(;;){
        /* Only expire a stream after the old mixer has completely stopped. */
        while(!tp_device.request){
            if(!SleepConditionVariableSRW(&tp_device.wake,&tp_device.lock,
                tp_device.parked?10000:INFINITE,0) && !tp_device.request && tp_device.parked){
                tp_audio_release();
                goto finish;
            }
        }
        int opening=tp_device.request==1;
        tp_device.result=FAILED(co)?-1:(opening?tp_audio_open():tp_audio_park());
        tp_device.request=0;
        WakeAllConditionVariable(&tp_device.wake);
        if(tp_device.result<0 || (!opening && !tp_device.parked))break;
    }
finish:
    tp_device.running=0;
    ReleaseSRWLockExclusive(&tp_device.lock);
    if(SUCCEEDED(co))CoUninitialize();
    return 0;
}

/* Called synchronously outside the mixer, once at init and once after join. */
static int tp_audio_request(int opening){
    LARGE_INTEGER a,b,hz;
    QueryPerformanceCounter(&a);
    AcquireSRWLockExclusive(&tp_device.lock);
    if(!tp_device.running && opening){
        HANDLE h=(HANDLE)_beginthreadex(NULL,0,tp_audio_owner,NULL,0,NULL);
        if(h){
            tp_device.running=1;
            CloseHandle(h);
        }
    }
    int result=opening?-1:0;
    if(tp_device.running){
        tp_device.request=opening?1:2;
        WakeAllConditionVariable(&tp_device.wake);
        while(tp_device.request)
            SleepConditionVariableSRW(&tp_device.wake,&tp_device.lock,INFINITE,0);
        result=tp_device.result;
    }
    ReleaseSRWLockExclusive(&tp_device.lock);
    if(getenv("TP_AUDIO_CHECK") || result<0){
        QueryPerformanceCounter(&b);
        QueryPerformanceFrequency(&hz);
        fprintf(stderr,"[tp-device] %s reused=%d failed=%d ms=%.3f qpc=%lld\n",
            opening?"open":"stop",result>0,result<0,
            (b.QuadPart-a.QuadPart)*1000./hz.QuadPart,b.QuadPart);
    }
    return result;
}
static int audio_backend_init(void){return tp_audio_request(1)<0?-1:0;}
static void audio_backend_shutdown(void){tp_audio_request(0);}
