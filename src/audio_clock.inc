#include "audio_volume.h"

/* A 256-frame PS3 period at 48 kHz is 5 1/3 ms. A shared-mode Windows
 * device often takes 480 samples per wake. Never use one wake to timestamp
 * two guest events when a steady device queue can cover both deadlines. */
#if defined(_WIN32) && AUDIO_BACKEND_WASAPI
#include "audio_peak_guard.h"
#include "audio_limiter.h"
#include "audio_reserve.h"
typedef struct {
    LARGE_INTEGER hz, start;
    audio_pace_state pace;
    HANDLE timer;
    FILE* log;
    float gain;
    int clocked, guard, reserve, legacy_peaks;
    tp_audio_limiter limiter;
} tp_audio_state;
static tp_audio_state tp_audio;
static float tp_audio_peak;
static unsigned tp_audio_over;
static void tp_audio_begin(void) {
    memset(&tp_audio,0,sizeof(tp_audio));
    tp_audio.clocked=getenv("TP_AUDIO_CLOCK")!=NULL;
    tp_audio.reserve=tp_audio.clocked && s_wasapi_buf_frames>=256u*(AUDIO_PACE_QUEUE_HI_BLOCKS+1u)
                     && !getenv("TP_NO_AUDIO_RESERVE");
    if(tp_audio.reserve)fprintf(stderr,"[tp-audio] low watermark extended by 256 frames\n");
    const char* gain=getenv("TP_AUDIO_GAIN");
    float g=gain ? (float)atof(gain) : 1.0f;
    tp_audio.guard=getenv("TP_AUDIO_PEAK_GUARD")!=NULL;
    tp_audio.legacy_peaks=getenv("TP_LEGACY_AUDIO_PEAKS")!=NULL;
    tp_audio.gain=(g>0.0f && g<=1.0f)?g:1.0f;
    QueryPerformanceFrequency(&tp_audio.hz);
    QueryPerformanceCounter(&tp_audio.start);
    audio_pace_init(&tp_audio.pace,0);
    if(tp_audio.clocked){
        tp_audio.timer=CreateWaitableTimerExW(NULL,NULL,0x2,TIMER_ALL_ACCESS);
        if(!tp_audio.timer)tp_audio.timer=CreateWaitableTimerW(NULL,FALSE,NULL);
    }
    if(getenv("TP_AUDIO_CHECK")){
        tp_audio.log=fopen("audio-events.csv","a");
        if(tp_audio.log)fprintf(tp_audio.log,"start,%lld,%lld,%u,%d,%.6f\n",tp_audio.start.QuadPart,
            tp_audio.hz.QuadPart,s_wasapi_buf_frames,tp_audio.clocked,(double)tp_audio.gain);
    }
    if(tp_audio.guard)fprintf(stderr,"[tp-audio] stereo peak guard active\n");
    fprintf(stderr,"[tp-audio] steady=%d scale=%.4f queue=%u\n",
        tp_audio.clocked,(double)tp_audio.gain,s_wasapi_buf_frames);
}
static int tp_audio_defer(int room){
    if(!tp_audio.clocked || room<0 || s_wasapi_buf_frames<4*CELL_AUDIO_BLOCK_SAMPLES)return 0;
    LARGE_INTEGER stamp;QueryPerformanceCounter(&stamp);
    const unsigned long long elapsed=(unsigned long long)(stamp.QuadPart-tp_audio.start.QuadPart);
    const unsigned long long hz=(unsigned long long)tp_audio.hz.QuadPart;
    const unsigned long long ns=(elapsed/hz)*1000000000ull+(elapsed%hz)*1000000000ull/hz;
    const unsigned queued=tp_audio_pace_depth(s_wasapi_buf_frames-(unsigned)room,
                                              s_wasapi_buf_frames,tp_audio.reserve);
    audio_pace_decision d=audio_pace_decide(&tp_audio.pace,ns,queued,true);
    if(d.action==AUDIO_PACE_ACTION_MIX)return 0;
    if(d.action==AUDIO_PACE_ACTION_SLEEP){
        LARGE_INTEGER due;due.QuadPart=-(LONGLONG)((d.sleep_ns+99)/100);
        if(tp_audio.timer && SetWaitableTimer(tp_audio.timer,&due,0,NULL,NULL,FALSE)){
            WaitForSingleObject(tp_audio.timer,10);
        } else Sleep(1);
    }
    return 1;
}
static void tp_audio_note(unsigned long long block,int room){
    if(!tp_audio.log)return;
    LARGE_INTEGER stamp;QueryPerformanceCounter(&stamp);
    fprintf(tp_audio.log,"%llu,%lld,%d,%.7g,%u,%llu\n",block,stamp.QuadPart,
        room<0?-1:(int)s_wasapi_buf_frames-room,(double)tp_audio_peak,tp_audio_over,
        (unsigned long long)tp_audio.pace.reanchor_count);
    if((block&127u)==0u)fflush(tp_audio.log);
}
static void tp_audio_end(void){
    if(tp_audio.timer)CloseHandle(tp_audio.timer);
    if(tp_audio.log)fclose(tp_audio.log);
    tp_audio.timer=NULL;tp_audio.log=NULL;
}
#endif
