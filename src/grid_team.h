#pragma once
/* Private workers for one chain owner. Only verified independent grid
 * interiors enter here. The caller also drains the list and still owns
 * the ordered edges, mailbox and last local store.
 *
 * The ticket combines generation, open bit and number of claimed slots.
 * Late workers can skip a list. Only a successful CAS pins the stack
 * batch. Closing prevents new pins and joining waits out every old one.
 * Announcements are separate so a sleeping helper cannot consume the
 * final wake intended for the owner. */
enum { TP_TEAM_OPEN=128, TP_TEAM_COUNT=127, TP_TEAM_STEP=256 };
typedef struct {
    HANDLE thread[11];
    int count;
    unsigned sequence;
    __declspec(align(64)) volatile LONG announced;
    tp_batch *batch;
    __declspec(align(64)) volatile LONG tickets;
} tp_team;

static DWORD WINAPI tp_team_thread(void *ptr){
    tp_team *team=(tp_team*)ptr;
    LONG last=0;
    for(;;){
        LONG tag=__atomic_load_n(&team->announced,__ATOMIC_ACQUIRE);
        if(tag==last){
            for(unsigned j=0;j<256;j++){
                YieldProcessor();
                tag=__atomic_load_n(&team->announced,__ATOMIC_ACQUIRE);
                if(tag!=last)break;
            }
            if(tag==last){
                WaitOnAddress(&team->announced,&last,sizeof(last),INFINITE);
                continue;
            }
        }
        if(tag==1)return 0;
        last=tag;
        LONG n=__atomic_load_n(&team->tickets,__ATOMIC_ACQUIRE);
        while((n & ~TP_TEAM_COUNT)==tag){
            LONG got=InterlockedCompareExchange(&team->tickets,n+1,n);
            if(got==n){
                tp_worker_run(team->batch);
                LONG left=InterlockedDecrement(&team->tickets);
                if(!(left&(TP_TEAM_OPEN|TP_TEAM_COUNT)))WakeByAddressSingle((PVOID)&team->tickets);
                break;
            }
            n=got;
        }
    }
}
static void tp_team_stop(tp_team *team){
    if(!team->count)return;
    InterlockedExchange(&team->announced,1);
    WakeByAddressAll((PVOID)&team->announced);
    for(int j=0;j<team->count;j++){
        WaitForSingleObject(team->thread[j],INFINITE);
        CloseHandle(team->thread[j]);
    }
    team->count=0;
}
static int tp_team_create(tp_team *team,int lanes){
    if(lanes<2 || lanes>12)return 0;
    team->count=0;
    team->tickets=team->announced=0;
    team->sequence=0;
    while(team->count<lanes-1){
        HANDLE t=CreateThread(NULL,1u<<20,tp_team_thread,team,0,NULL);
        if(!t){tp_team_stop(team);return 0;}
        team->thread[team->count++]=t;
    }
    return 1;
}
static void tp_team_submit(tp_team *team,tp_batch *b){
    team->batch=b;
    team->sequence=(team->sequence+TP_TEAM_STEP)&0x7fffff00u;
    LONG version=(LONG)team->sequence|TP_TEAM_OPEN;
    InterlockedExchange(&team->tickets,version);
    InterlockedExchange(&team->announced,version);
    WakeByAddressAll((PVOID)&team->announced);
}
static void tp_team_finish(tp_team *team){
    LONG waiting=InterlockedAnd(&team->tickets,~TP_TEAM_OPEN);
    if(!(waiting&TP_TEAM_COUNT))return;
    for(unsigned j=0;;j++){
        LONG n=__atomic_load_n(&team->tickets,__ATOMIC_ACQUIRE);
        if(!(n&TP_TEAM_COUNT))return;
        if(j<128)YieldProcessor();
        else WaitOnAddress(&team->tickets,&n,sizeof(n),INFINITE);
    }
}
/* The dispatcher itself counts as one lane. Count only physical cores
 * that the current process can actually use. Keep explicit lane counts,
 * unsupported topologies and group-spanning applications unchanged. */
static int tp_team_lanes(int requested){
    const char *opt=getenv("TP_GRID_AUTO");
    if(!opt || opt[0]!='1' || opt[1] || requested<2)return requested;
    DWORD_PTR process,system;
    if(GetActiveProcessorGroupCount()!=1 ||
       !GetProcessAffinityMask(GetCurrentProcess(),&process,&system))return requested;
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION info[256];
    DWORD size=sizeof(info);
    if(!GetLogicalProcessorInformation(info,&size) || size%sizeof(*info))return requested;
    unsigned cores=0;
    DWORD_PTR available=0;
    for(unsigned i=0;i<size/sizeof(*info);i++){
        if(info[i].Relationship!=RelationProcessorCore)continue;
        DWORD_PTR mask=info[i].ProcessorMask&process;
        if(mask&available)return requested;
        available|=mask;
        if(mask)cores++;
    }
    if(available!=process || !cores)return requested;
    // With four CPU threads, a fourth grid lane can leave no execution
    // slot for command delivery, Havok, audio or presentation. Keep all
    // four lanes when even one SMT sibling is available to the process.
    if(cores==4 && requested>=4){
        unsigned threads=0;
        for(DWORD_PTR bits=available;bits;bits&=bits-1)++threads;
        if(threads==4)return 3;
    }
    if(cores>=(unsigned)requested)return requested;
    return cores<2 ? 2 : (int)cores;
}
#ifndef TP_TEAM_UNIT
static __declspec(thread) tp_team tp_main_team;
static int tp_team_use(int lanes,int liquid){
    if(liquid)return 0;
    static __declspec(thread) int use=-1;
    if(use<0){
        const char *flag=getenv("TP_GRID_TEAM");
        use=flag && flag[0]=='1' && !flag[1] && tp_team_create(&tp_main_team,lanes);
        if(use)fprintf(stderr,"[tp-team] started lanes=%d\n",lanes);
    }
    return use;
}
#endif
