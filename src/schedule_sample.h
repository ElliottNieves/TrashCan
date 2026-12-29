#pragma once
// Opt-in profiling of this player's own threads during an automated benchmark.
// Only game-image instruction offsets are logged. Never hold a suspended
// thread across an allocation, logging call or another suspension.
#include <tlhelp32.h>
namespace tp_profile_cpu {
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
        if(flip>=1961)break;
        if(!(round++%160)){
            HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
            if(snap!=INVALID_HANDLE_VALUE){
                THREADENTRY32 te{sizeof(te)};
                if(Thread32First(snap,&te))do{
                    if(te.th32OwnerProcessID!=pid || te.th32ThreadID==self || count>=256)continue;
                    unsigned j=0;
                    for(;j<count;++j)if(threads[j].tid==te.th32ThreadID)break;
                    if(j<count)continue;
                    HANDLE h=OpenThread(THREAD_QUERY_LIMITED_INFORMATION|THREAD_GET_CONTEXT|THREAD_SUSPEND_RESUME,FALSE,te.th32ThreadID);
                    if(!h)continue;
                    auto &t=threads[count++];
                    t={h,te.th32ThreadID};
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
    if(started.load(std::memory_order_relaxed)||cellGcm_flip_request_count()<810||started.exchange(true))return;
    HANDLE h=CreateThread(nullptr,0,run,nullptr,0,nullptr);
    if(h)CloseHandle(h);
}
}
