/* Optional QPC timing around the audio producer. The first call is just
 * before WAIT_SIGNAL. fast.cmake stamps tp_worker_out just after it returns.
 * This task runs on its own Windows thread, outside the physics worker pool. */
static _Thread_local unsigned long long tp_audio_steps,tp_audio_checks;
_Thread_local int tp_audio_image_seen;
_Thread_local unsigned long long tp_codec_ticks;
static _Thread_local LONGLONG tp_worker_out;
static _Thread_local int tp_trace_worker=-1;
static _Thread_local int tp_trace_csv,tp_heavy_audio;

typedef struct {
    LONGLONG hz, start, last, total, max_run, max_gap;
    unsigned long long max_steps, slow_steps;
    unsigned n, late, streak, longest;
} tp_mix_window;

/* TP_HEAVY_AUDIO=trace keeps priority unchanged for comparison. Modes 1 to 5
 * request one normal-class step only after confirming the image AND taskset.
 * Legacy numeric settings now select the same native decoder.
 * Never change an existing priority override or the device's clock thread. */
static void tp_mixer_window(LONGLONG enter,LONGLONG leave){
    static _Thread_local tp_mix_window s;
    if(!tp_audio_image_seen)return;
    if(!s.hz){
        LARGE_INTEGER f;
        if(!QueryPerformanceFrequency(&f) || !f.QuadPart)return;
        s.hz=f.QuadPart;
        HANDLE self=GetCurrentThread();
        int before=GetThreadPriority(self);
        if(tp_heavy_audio>=1 && tp_heavy_audio<=5 && before==THREAD_PRIORITY_NORMAL)
            SetThreadPriority(self,THREAD_PRIORITY_ABOVE_NORMAL);
        fprintf(stderr,"[tp-mixer] audio worker mode=%d priority=%d->%d\n",
                tp_heavy_audio,before,GetThreadPriority(self));
    }
    if(!enter || leave<enter)return;
    if(!s.start)s.start=enter;
    LONGLONG work=leave-enter;
    if(s.last && enter-s.last>s.max_gap)s.max_gap=enter-s.last;
    s.last=enter;
    s.n++;
    s.total+=work;
    if(work>s.max_run){s.max_run=work;s.slow_steps=tp_audio_steps;}
    if(tp_audio_steps>s.max_steps)s.max_steps=tp_audio_steps;
    /* One observed task round per two 256-sample blocks at 48 kHz. A
     * long round is a risk marker, not proof of a silent output block. */
    if(work*48000LL>512LL*s.hz){
        s.late++;
        if(++s.streak>s.longest)s.longest=s.streak;
    }else s.streak=0;
    if(leave-s.start<5*s.hz)return;
    const double ms=1000.0/(double)s.hz;
    fprintf(stderr,"[tp-mixer] rounds=%u meanMs=%.3f maxMs=%.3f maxStartGapMs=%.3f "
            "overBudget=%u longestStreak=%u slowSteps=%llu maxSteps=%llu\n",
            s.n,s.total*ms/s.n,s.max_run*ms,s.max_gap*ms,
            s.late,s.longest,s.slow_steps,s.max_steps);
    tp_mix_window next={0};
    next.hz=s.hz;
    next.last=enter;
    s=next;
}

static void tp_audio_round(unsigned int ea,unsigned int tid){
    if(tid || ea!=0x009f3b80u)return;
    if(tp_trace_worker<0){
        const char *mode=getenv("TP_HEAVY_AUDIO");
        tp_heavy_audio=mode && !strcmp(mode,"1")?1:mode && !strcmp(mode,"2")?2:
                       mode && !strcmp(mode,"3")?3:mode && !strcmp(mode,"4")?4:
                       mode && !strcmp(mode,"5")?5:mode && !strcmp(mode,"trace")?6:0;
        tp_trace_csv=getenv("TP_AUDIO_CHECK") && getenv("TP_GRID_BENCH");
        tp_trace_worker=tp_trace_csv || tp_heavy_audio;
    }
    if(!tp_trace_worker)return;
    /* Only task 0 of this taskset runs here. Keep one stream through port restarts. */
    static FILE *fp;
    static _Thread_local unsigned count;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    if(tp_heavy_audio)tp_mixer_window(tp_worker_out,q.QuadPart);
    if(tp_trace_csv && !fp)fp=fopen("audio-spu.csv","a");
    if(tp_trace_csv && fp && tp_worker_out){
        fprintf(fp,"%lld,%lld,%llu,%llu,%llu\n",tp_worker_out,q.QuadPart,
                tp_codec_ticks,tp_audio_steps,tp_audio_checks);
        if((++count&127)==0)fflush(fp);
    }
    tp_codec_ticks=tp_audio_steps=tp_audio_checks=0;
    tp_worker_out=0;
}
