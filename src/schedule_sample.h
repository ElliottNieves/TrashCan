#pragma once
// Opt-in profiling of the game's own threads during an automated benchmark.
// Only game-image instruction offsets are logged. Never hold a suspended
// thread across an allocation, logging call or another suspension.
#include <tlhelp32.h>
namespace tp_profile_cpu {
// Permit a short, isolated profile of the intro or loading transitions.
// These switches are read only by the non-interactive diagnostic path.
static unsigned boundary(const char *name,unsigned fallback){
    const char *s=std::getenv(name);
    if(!s || !*s)return fallback;
    char *end=nullptr;
    unsigned long n=std::strtoul(s,&end,10);
    return end && !*end && n>=1 && n<=12000 ? unsigned(n):fallback;
}
static unsigned first(){static const unsigned n=boundary("TP_SCHEDULE_FIRST",810);return n;}
static unsigned last(){static const unsigned n=boundary("TP_SCHEDULE_END",1961);return n;}
struct Thread {
    HANDLE h;
    DWORD tid;
    unsigned long long start,delta;
};
static DWORD WINAPI run(void *){
    FILE *output=std::fopen("schedule.tsv","wb");
    if(!output)return 1;
    const auto base=(uintptr_t)GetModuleHandleW(nullptr);
    auto nt=(const IMAGE_NT_HEADERS*)(base+((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    const auto end=base+nt->OptionalHeader.SizeOfImage;
    Thread threads[256]{};
    unsigned count=0,round=0;
    std::fprintf(output,"flip\tqpc\ttid\tcycles\trva\n");
    const auto pid=GetCurrentProcessId(),self=GetCurrentThreadId();
    for(;;){
        Sleep(2);
        const auto flip=cellGcm_flip_request_count();
        if(flip>=last())break;
        if(!(round++%160)){
            HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
            if(snap!=INVALID_HANDLE_VALUE){
                THREADENTRY32 te{};
                te.dwSize=sizeof(te);
                if(Thread32First(snap,&te))do{
                    if(te.th32OwnerProcessID!=pid || te.th32ThreadID==self || count>=256)continue;
                    unsigned j=0;
                    for(;j<count;++j)if(threads[j].tid==te.th32ThreadID)break;
                    if(j<count)continue;
                    HANDLE h=OpenThread(THREAD_QUERY_LIMITED_INFORMATION|THREAD_GET_CONTEXT|THREAD_SUSPEND_RESUME,FALSE,te.th32ThreadID);
                    if(!h)continue;
                    auto &t=threads[count++];
                    t={h,te.th32ThreadID,0,0};
                    QueryThreadCycleTime(h,&t.start);
                }while(Thread32Next(snap,&te));
                CloseHandle(snap);
            }
            std::fflush(output);
        }
        const auto stamp=now();
        for(unsigned i=0;i<count;++i){
            auto &t=threads[i];
            unsigned long long cycles=0;
            if(!QueryThreadCycleTime(t.h,&cycles))continue;
            auto delta=cycles-t.start;
            t.start=cycles;
            if(delta<40000)continue;
            uintptr_t pc=0;
            if(delta>350000){
                CONTEXT c{};
                c.ContextFlags=CONTEXT_CONTROL;
                if(SuspendThread(t.h)!=(DWORD)-1){
                    const BOOL got=GetThreadContext(t.h,&c);
                    ResumeThread(t.h);
                    if(got && c.Rip>=base && c.Rip<end)pc=c.Rip-base;
                }
            }
            std::fprintf(output,"%u\t%lld\t%lu\t%llu\t%llx\n",flip,stamp,t.tid,delta,(unsigned long long)pc);
        }
    }
    for(unsigned i=0;i<count;++i)CloseHandle(threads[i].h);
    std::fclose(output);
    return 0;
}
static void start(){
    static std::atomic<bool> started{};
    const auto flip=cellGcm_flip_request_count();
    if(started.load(std::memory_order_relaxed)||flip<first()||flip>=last()||started.exchange(true))return;
    HANDLE h=CreateThread(nullptr,0,run,nullptr,0,nullptr);
    if(h)CloseHandle(h);
}
}
