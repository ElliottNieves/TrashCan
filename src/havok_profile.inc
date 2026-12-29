/* TPHavokProbe only. One sample from a uniformly chosen active Havok
 * task at each tick. These are wall-time PCs, including blocked tasks.
 * The selected task cannot unregister or exit until the shared lock drops.
 * No process enumeration, symbol loading, or foreign addresses in the log. */
extern unsigned cellGcm_flip_request_count(void);
typedef struct tp_hk_slot {
    struct tp_hk_slot *next;
    DWORD tid;
    unsigned image,task;
} tp_hk_slot;

static SRWLOCK tp_hk_lock=SRWLOCK_INIT;
static tp_hk_slot *tp_hk_active;
static volatile LONG tp_hk_status;
static unsigned tp_hk_end;

static DWORD WINAPI tp_hk_sampler(void *unused){
    (void)unused;
    FILE *f=fopen("havok-pcs.tsv","wbx");
    if(!f){
        fprintf(stderr,"[tp-havok-profile] cannot create profile\n");
        InterlockedExchange(&tp_hk_status,-1);
        return 1;
    }
    const uintptr_t base=(uintptr_t)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *dos=(const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS *pe=(const IMAGE_NT_HEADERS*)(base+dos->e_lfanew);
    const uintptr_t end=base+pe->OptionalHeader.SizeOfImage;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    unsigned samples=0,failed=0,busy=0,idle=0,seed=80881;
    fprintf(f,"flip\tqpc\ttid\timage\ttask\tactive\trva\tprobe_ticks\n");
    fflush(f);
    /* Sleep(1) alone can round to 15.6ms. Leave the process/system timer
     * resolution unchanged and request a private one-shot tick instead. */
    HANDLE timer=CreateWaitableTimerExW(NULL,NULL,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE|SYNCHRONIZE);
    LARGE_INTEGER due;
    due.QuadPart=-10000;
    fprintf(stderr,"[tp-havok-profile] first=1740 end=%u frequency=%lld\n",tp_hk_end,frequency.QuadPart);
    for(;;){
        if(!timer || !SetWaitableTimer(timer,&due,0,NULL,NULL,FALSE) ||
           WaitForSingleObject(timer,20)!=WAIT_OBJECT_0)Sleep(1);
        unsigned flip=cellGcm_flip_request_count();
        if(flip>=tp_hk_end)break;
        if(flip<1740)continue;
        if(!TryAcquireSRWLockShared(&tp_hk_lock)){++busy;continue;}
        unsigned count=0;
        for(tp_hk_slot *s=tp_hk_active;s;s=s->next)++count;
        if(!count){
            ReleaseSRWLockShared(&tp_hk_lock);
            ++idle;
            continue;
        }
        seed=seed*1664525u+1013904223u;
        unsigned selected=(unsigned)(((uint64_t)seed*count)>>32);
        tp_hk_slot *p=tp_hk_active;
        while(selected-->0)p=p->next;
        const tp_hk_slot slot=*p;
        CONTEXT c={0};
        c.ContextFlags=CONTEXT_CONTROL;
        BOOL ok=FALSE;
        LARGE_INTEGER q,t;
        QueryPerformanceCounter(&q);
        HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,slot.tid);
        if(h && SuspendThread(h)!=(DWORD)-1){
            /* Never allocate, perform I/O or take another lock here. */
            ok=GetThreadContext(h,&c);
            ResumeThread(h);
        }
        ReleaseSRWLockShared(&tp_hk_lock);
        QueryPerformanceCounter(&t);
        if(h)CloseHandle(h);
        if(!ok){++failed;continue;}
        unsigned long long rva=(c.Rip>=base && c.Rip<end)?c.Rip-base:0;
        fprintf(f,"%u\t%lld\t%lu\t%u\t%u\t%u\t%llx\t%lld\n",
                flip,q.QuadPart,slot.tid,slot.image,slot.task,count,rva,t.QuadPart-q.QuadPart);
        if(!(++samples&63u))fflush(f);
    }
    if(timer)CloseHandle(timer);
    InterlockedExchange(&tp_hk_status,-1);
    fclose(f);
    fprintf(stderr,"[tp-havok-profile] samples=%u idle=%u busy=%u failed=%u\n",samples,idle,busy,failed);
    return 0;
}

static int tp_hk_enter(tp_hk_slot *slot,unsigned image,unsigned task){
    if(image!=281619384 && image!=298404646)return 0;
    LONG state=InterlockedCompareExchange(&tp_hk_status,0,0);
    if(state<0 || cellGcm_flip_request_count()<1740)return 0;
    if(state==0 && InterlockedCompareExchange(&tp_hk_status,1,0)==0){
        const char *mode=getenv("TP_HAVOK_PROFILE"),*bench=getenv("TP_GRID_BENCH");
        const char *replay=getenv("TP_REPLAY_PAD"),*limit=getenv("TP_SAMPLE_END");
        const char *menu=getenv("TP_TRACE_MENU");
        int scripted=(replay && !strcmp(replay,"1")) ||
                     (menu && !strcmp(menu,"1") && getenv("PAD_SCRIPT") && getenv("TP_STALLS"));
        if(!mode || strcmp(mode,"1") || !bench || strcmp(bench,"1") ||
           !scripted || getenv("TP_INTERACTIVE")){
            InterlockedExchange(&tp_hk_status,-1);
            return 0;
        }
        tp_hk_end=limit?(unsigned)atoi(limit):11940u;
        HANDLE h=CreateThread(NULL,0,tp_hk_sampler,NULL,0,NULL);
        if(!h){InterlockedExchange(&tp_hk_status,-1);return 0;}
        CloseHandle(h);
        InterlockedCompareExchange(&tp_hk_status,2,1);
        state=InterlockedCompareExchange(&tp_hk_status,0,0);
    }
    if(state!=2)return 0;
    slot->tid=GetCurrentThreadId();
    slot->image=image;
    slot->task=task;
    AcquireSRWLockExclusive(&tp_hk_lock);
    slot->next=tp_hk_active;
    tp_hk_active=slot;
    ReleaseSRWLockExclusive(&tp_hk_lock);
    return 1;
}

static void tp_hk_leave(tp_hk_slot *slot){
    AcquireSRWLockExclusive(&tp_hk_lock);
    tp_hk_slot **link=&tp_hk_active;
    while(*link && *link!=slot)link=&(*link)->next;
    if(*link)*link=slot->next;
    ReleaseSRWLockExclusive(&tp_hk_lock);
}
