// Protect the credit count and its guest memory mirror together. Notifications
// may arrive before the walker reaches GUARD or while it consumes a credit.
// One CV per guard prevents waking unrelated chains. Always retest the count.
static SRWLOCK tp_guards=SRWLOCK_INIT;
static CONDITION_VARIABLE tp_cv[MAX_JOBGUARDS]; // CONDITION_VARIABLE_INIT is zero
// A stage owns its guards until Shutdown + Join, including idle periods of
// arbitrary length. A timeout cannot distinguish a paused game from a dead
// worker. Never let an old waiter consume the next stage's notifications.
static struct {u32 owner; int stopping;} tp_guard_state[MAX_JOBGUARDS];
static int tp_poll;
s32 cellSpursJobGuardInitialize(u64 jc,u64 guard,u32 count,u32 requested,u32 reset){
    AcquireSRWLockExclusive(&tp_guards);
    tp_poll=getenv("TP_POLL_GUARD")!=NULL;
    s32 result=tp_init_guard(jc,guard,count,requested,reset);
    if(result==CELL_OK){
        int i=jg_find((u32)guard);
        if(i>=0){
            tp_guard_state[i].owner=(u32)jc;
            tp_guard_state[i].stopping=0;
        }
    }else fprintf(stderr,"[tp-guard-fail] init chain=%08x guard=%08x result=%08x\n",
                  (u32)jc,(u32)guard,(u32)result);
    ReleaseSRWLockExclusive(&tp_guards);
    return result;
}
static void tp_guard_shutdown(u32 jc){
    AcquireSRWLockExclusive(&tp_guards);
    for(int i=0;i<MAX_JOBGUARDS;i++)if(tp_guard_state[i].owner==jc){
        tp_guard_state[i].stopping=1;
        WakeAllConditionVariable(&tp_cv[i]);
    }
    ReleaseSRWLockExclusive(&tp_guards);
}
// Only after the host walker exits. The guest can reuse its storage on return.
static void tp_guard_join(u32 jc){
    AcquireSRWLockExclusive(&tp_guards);
    unsigned released=0;
    for(int i=0;i<MAX_JOBGUARDS;i++){
        if(tp_guard_state[i].owner!=jc || !tp_guard_state[i].stopping)continue;
        s_jobguards[i].active=0;
        tp_guard_state[i].owner=0;
        ++released;
    }
    ReleaseSRWLockExclusive(&tp_guards);
    if(released)fprintf(stderr,"[tp-guard] joined chain=%08x released=%u\n",jc,released);
}
s32 cellSpursJobGuardNotify(u64 guard){
    AcquireSRWLockExclusive(&tp_guards);
    s32 result=tp_notify_guard(guard);
    int i=jg_find((u32)guard);
    if(result==CELL_OK && i>=0 && s_jobguards[i].pending>=s_jobguards[i].reset){
        tp_record(tp_stamp(),5,i,0,(u32)guard);
        if(!tp_poll)WakeAllConditionVariable(&tp_cv[i]);
    }
    ReleaseSRWLockExclusive(&tp_guards);
    return result;
}
s32 cellSpursJobGuardReset(u64 guard){
    AcquireSRWLockExclusive(&tp_guards);
    s32 result=tp_reset_guard(guard);
    ReleaseSRWLockExclusive(&tp_guards);
    return result;
}
static int jg_wait(u32 ea){
    AcquireSRWLockExclusive(&tp_guards);
    int i=jg_find(ea);
    if(i<0){ReleaseSRWLockExclusive(&tp_guards);return 1;}
    while(!tp_guard_state[i].stopping && s_jobguards[i].pending<s_jobguards[i].reset){
        if(tp_poll){
            ReleaseSRWLockExclusive(&tp_guards);
            Sleep(1);
            AcquireSRWLockExclusive(&tp_guards);
        }else{
            SleepConditionVariableSRW(&tp_cv[i],&tp_guards,INFINITE,0);
        }
    }
    if(tp_guard_state[i].stopping){
        ReleaseSRWLockExclusive(&tp_guards);
        return 0;
    }
    s_jobguards[i].pending-=s_jobguards[i].reset;
    if(!s_jobguards[i].auto_reset)s_jobguards[i].reset=0;
    s_jobguards[i].count=s_jobguards[i].reset;
    vm_write32(ea,s_jobguards[i].count);
    ReleaseSRWLockExclusive(&tp_guards);
    return 1;
}
