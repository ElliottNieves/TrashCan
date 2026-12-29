// Dedicated to this title's allowlisted Havok tasks. An idle worker
// advertises exactly one slot, protected by tp_task_lock until it removes
// the slot at retirement or a submitter claims it. Never queue a task behind
// an active one. It may signal the task that's currently waiting.
typedef struct tp_idle {
    struct tp_idle *next;
    CONDITION_VARIABLE ready;
    spu_async_job *job;
} tp_idle;
static SRWLOCK tp_task_lock=SRWLOCK_INIT;
static tp_idle *tp_free_threads;
static LONG tp_created,tp_reused;
static DWORD WINAPI tp_task_loop(LPVOID arg){
    tp_idle slot={0};
    slot.job=(spu_async_job*)arg;
    InitializeConditionVariable(&slot.ready);
    for(;;){
        // Retain upstream setup, fresh context and local store, completion
        // callbacks and both stack-range cleanup calls for every dispatch.
        spu_async_thread(slot.job);
        AcquireSRWLockExclusive(&tp_task_lock);
        slot.job=NULL;
        slot.next=tp_free_threads;
        tp_free_threads=&slot;
        while(!slot.job){
            if(!SleepConditionVariableSRW(&slot.ready,&tp_task_lock,2000,0) && !slot.job){
                tp_idle **link=&tp_free_threads;
                while(*link!=&slot)link=&(*link)->next;
                *link=slot.next;
                ReleaseSRWLockExclusive(&tp_task_lock);
                return 0;
            }
        }
        ReleaseSRWLockExclusive(&tp_task_lock);
    }
}
static int tp_launch_task(spu_async_job *j){
    AcquireSRWLockExclusive(&tp_task_lock);
    tp_idle *slot=tp_free_threads;
    if(slot){
        tp_free_threads=slot->next;
        slot->job=j;
        WakeConditionVariable(&slot->ready);
        ReleaseSRWLockExclusive(&tp_task_lock);
        LONG n=InterlockedIncrement(&tp_reused);
        if((n==1 || n%8192==0) && getenv("TP_GRID_BENCH"))
            fprintf(stderr,"[task-threads] reused=%ld created=%ld\n",n,InterlockedCompareExchange(&tp_created,0,0));
        return 1;
    }
    ReleaseSRWLockExclusive(&tp_task_lock);
    HANDLE h=CreateThread(NULL,256u<<20,tp_task_loop,j,STACK_SIZE_PARAM_IS_A_RESERVATION,NULL);
    if(!h)return 0;
    InterlockedIncrement(&tp_created);
    CloseHandle(h);
    return 1;
}
