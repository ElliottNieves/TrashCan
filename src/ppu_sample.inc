// Diagnostic only. Restrict PC samples to the PPU thread that made the RESC
// request. Resolve RVAs offline against the matching executable's linker map.
namespace {
static const unsigned tp_pc_begin=std::getenv("TP_REPLAY_PAD") && !std::getenv("TP_DIAGNOSTIC_STAGE")?4800:1740;
static const unsigned tp_pc_end=std::getenv("TP_REPLAY_PAD")?
    (std::getenv("TP_SAMPLE_END")?unsigned(std::atoi(std::getenv("TP_SAMPLE_END"))):8100u):2850u;
static DWORD WINAPI tp_pc_sampler(void *arg){
    HANDLE target=(HANDLE)arg;
    FILE* file=fopen("ppu-samples.tsv","wb");
    if(!file){CloseHandle(target);return 1;}
    auto base=(uintptr_t)GetModuleHandleW(nullptr);
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
    auto end=base+nt->OptionalHeader.SizeOfImage;
    fprintf(file,"flip\tqpc\trva\n");
    for(;;){
        const unsigned flip=cellGcm_flip_request_count();
        if(flip>=tp_pc_end)break;
        if(flip>=tp_pc_begin){
            CONTEXT c{};
            c.ContextFlags=CONTEXT_CONTROL;
            if(SuspendThread(target)==(DWORD)-1)break;
            BOOL got=GetThreadContext(target,&c);
            // Never perform I/O, call allocation or take a library lock until
            // the sampled thread has resumed.
            ResumeThread(target);
            if(got)fprintf(file,"%u\t%lld\t%llx\n",flip,now(),
                (c.Rip>=base && c.Rip<end)?(unsigned long long)(c.Rip-base):0ull);
        }
        Sleep(1);
    }
    fclose(file);
    CloseHandle(target);
    return 0;
}
}
#include "schedule_sample.h"
extern "C" void tp_observe_ppu(){
    static const bool cpuTrace=std::getenv("TP_SCHEDULE_SAMPLE") && std::getenv("TP_GRID_BENCH") && !std::getenv("TP_INTERACTIVE");
    if(cpuTrace)tp_profile_cpu::start();
    static const bool sample=std::getenv("TP_PPU_SAMPLE")!=nullptr;
    static std::atomic<bool> started{};
    if(!sample || started.load() || cellGcm_flip_request_count()<1700 || started.exchange(true))return;
    HANDLE target=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT,FALSE,GetCurrentThreadId());
    if(!target)return;
    HANDLE sampler=CreateThread(nullptr,0,tp_pc_sampler,target,0,nullptr);
    if(sampler)CloseHandle(sampler);else CloseHandle(target);
}
extern "C" void tp_read_scale(unsigned lr,double value){
    static const bool sample=std::getenv("TP_PPU_SAMPLE")!=nullptr;
    if(!sample)return;
    unsigned flip=cellGcm_flip_request_count();
    if(flip<tp_pc_begin || flip>=tp_pc_end)return;
    // One record per callsite per flip, with multiplicity. No guest reads.
    static thread_local struct Site { unsigned lr,flip,n; double first; } sites[8]{};
    for(auto& site:sites){
        if(site.lr && site.lr!=lr)continue;
        if(site.flip!=flip){
            if(site.n)fprintf(stderr,"[tp-scale] %u %lu %x %u %.9g\n",site.flip,GetCurrentThreadId(),lr,site.n,site.first);
            site={lr,flip,0,value};
        }
        ++site.n;
        break;
    }
}
