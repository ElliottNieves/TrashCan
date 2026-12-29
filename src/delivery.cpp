// Single bounded capture. Publish records only when all their fields are set.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
#include "delivery.h"
extern "C" unsigned cellGcm_flip_request_count();
static unsigned detail_start(){
    const char *s=std::getenv("TP_DETAIL_FIRST");
    unsigned n=s?unsigned(std::atoi(s)):0;
    return n>=1404 && n<=11960?n:1800u;
}
extern "C" const unsigned tp_detail_first=detail_start();
namespace {
struct Record {
    int64_t start,stop;
    unsigned tid,flip,kind,id,lr,value;
    std::atomic<bool> ready;
};
const bool stalls=std::getenv("TP_STALLS")!=nullptr;
const unsigned tp_stall_first=[](){
    const char *value=std::getenv("TP_STALL_FIRST");
    const unsigned start=value ? unsigned(std::atoi(value)) : 1740u;
    return start>=1740u && start<=8400u ? start : 1740u;
}();
// Each observed patch can start a fresh drain and another self-jump.
// Long captures allocate once, never on the active recording path.
const unsigned capacity=stalls?4194304:131072;
std::atomic<unsigned> requester{};
// Only allocate for an active capture. Keep the pool alive through exit so
// a delayed publisher cannot touch a retired buffer after the capture closes.
Record* events=nullptr;
std::atomic<unsigned> count{};
std::atomic<bool> enabled{};
int64_t threshold;
std::atomic<unsigned> clocks[6]{};
int64_t now(){LARGE_INTEGER t; QueryPerformanceCounter(&t);return t.QuadPart;}
}
#include "ppu_sample.inc"
// A label store can wake a sleeping host thread. Its 500 us guest delay
// still runs to completion, and only the guest decides whether to proceed.
// Wakes are hints. A raced, lost or spurious wake cannot bypass a predicate.
namespace {
const bool labelNotify=std::getenv("TP_LEGACY_LABEL_SLEEP")==nullptr;
volatile LONG labelSequence[2]={};
// Record the current stage, not the next flip's stores. Latch inside the
// existing flip lock and print immediately after the lock is dropped.
const bool tailWake=std::getenv("TP_TAIL_WAKE")!=nullptr;
thread_local int64_t lastLatch=0;
const bool trackDeadline=std::getenv("TP_TIMELINE")!=nullptr;
std::atomic<int64_t> labelTime[2]{};
int64_t requestStamp;
unsigned requestSerial;
thread_local struct {
    int64_t at, due, request, callback, label;
    unsigned serial;
} completion;
}
#include "flip_window.inc"
extern "C" void tp_hint_write(unsigned lane) {
    if(trackDeadline)labelTime[lane].store(now(),std::memory_order_relaxed);
    if(!labelNotify)return;
    InterlockedIncrement(&labelSequence[lane]);
    WakeByAddressAll((PVOID)&labelSequence[lane]);
}
extern "C" void tp_request_time(unsigned serial){
    if(!trackDeadline && !retryPair)return;
    requestSerial=serial;
    requestStamp=now();
}
extern "C" int tp_tail_wake(){
    if(!tailWake || !lastLatch)return 0;
    static const int64_t hz=[](){
        LARGE_INTEGER f;QueryPerformanceFrequency(&f);return f.QuadPart;
    }();
    const int64_t age=now()-lastLatch;
    return age>=hz*24/1000 && age<hz/25;
}
extern "C" void tp_latch_time(unsigned serial){
    // The flip lock guards both the serial and its timestamp.
    int timely=0;
    if(retryPair && window.ticks==3 && requestSerial==serial){
        static const int64_t hz=[](){
            LARGE_INTEGER f;QueryPerformanceFrequency(&f);return f.QuadPart;
        }();
        timely=tp_window_in_budget(completion.due,requestStamp,hz);
    }
    tp_window_complete(&window,timely);
    if(tailWake)lastLatch=completion.due;
    if(!trackDeadline)return;
    completion.at=now();
    completion.request=requestSerial==serial ? requestStamp : 0;
    completion.serial=serial;
    completion.callback=labelTime[1].load(std::memory_order_relaxed);
    completion.label=labelTime[0].load(std::memory_order_relaxed);
}
extern "C" void tp_deadline_time(int64_t when){
    tp_window_tick(&window);
    completion.due=when;
}
extern "C" int tp_hint_sleep(unsigned lane) {
    if(!labelNotify)return 0;
    volatile LONG *counter=&labelSequence[lane];
    LONG prior=InterlockedCompareExchange(counter,0,0);
    static const int64_t halfMs=[](){
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        return (hz.QuadPart+1999)/2000;
    }();
    const int64_t until=now()+halfMs;
    WaitOnAddress(counter,&prior,sizeof(prior),1);
    while(now()<until)SwitchToThread();
    return 1;
}
// A single hint per flip while the PPU checks six flags. Their producer
// reads GCM label 201. Never advance the FIFO or set the flags here.
extern "C" void tp_gate_wait(){
    static const bool active=std::getenv("TP_GATE_WAKE")!=nullptr;
    if(!active)return;
    static thread_local unsigned prior=~0u;
    unsigned request=cellGcm_flip_request_count();
    if(prior==request)return;
    if(prior==~0u)std::fprintf(stderr,"[tp-gate] early FIFO wake active\n");
    prior=request;
    tp_label_wait();
    tp_record(tp_stamp(),22,201,0,0);
}
// Count calls from the original pacing routine separately from real clock
// ticks. Never poll the guest counter as a diagnostic: the HLE increments it.
extern "C" void tp_count_clock(unsigned kind){
    static const bool bench=std::getenv("TP_GRID_BENCH")!=nullptr;
    if(bench && kind<6)clocks[kind].fetch_add(1,std::memory_order_relaxed);
}
extern "C" void tp_report_latch(unsigned request){
    pairedLatch=request;
    if(logMenu && (roomId || (request>=1000 && request<1060)))
        std::fprintf(stderr,"[tp-room-latch] %u %lld %lld\n",request,completion.due,now());
    if(trackDeadline && completion.at){
        if(request>=1400 && request<=12000)
            std::fprintf(stderr,"[tp-deadline-row] %u %u %lld %lld %lld %lld %lld\n",
                request,completion.serial,completion.due,completion.at,
                completion.callback,completion.label,completion.request);
        completion.at=0;
    }
}
extern "C" void tp_log_clocks(unsigned request){
    // Sample at the actual presentation boundaries. CPU time is summed
    // across cores for the process and includes the ticker thread.
    if(request==1740 || request==2940 || request==4140 || request%600==0){
        FILETIME made,ended,pk,pu,tk,tu;
        auto ticks=[](FILETIME f)->unsigned long long {
            return (static_cast<unsigned long long>(f.dwHighDateTime)<<32)|f.dwLowDateTime;
        };
        if(GetProcessTimes(GetCurrentProcess(),&made,&ended,&pk,&pu) &&
           GetThreadTimes(GetCurrentThread(),&made,&ended,&tk,&tu))
            std::fprintf(stderr,"[tp-cpu] %u %lu %llu %llu\n",request,GetCurrentThreadId(),
                ticks(pk)+ticks(pu),ticks(tk)+ticks(tu));
    }
    if(stalls)tp_window(request);
    if(request>=1400 && request<=12000 && request%60==0)
        std::fprintf(stderr,"[tp-cadence] %u %u %u %u %u %u %u\n",request,
            clocks[0].load(),clocks[1].load(),clocks[2].load(),clocks[3].load(),
            clocks[4].load(),clocks[5].load());
}
extern "C" int64_t tp_stamp(){
    return enabled.load(std::memory_order_acquire)?now():0;
}
extern "C" void tp_record(int64_t start,unsigned kind,unsigned id,unsigned lr,unsigned value){
    if(!start)return;
    auto end=now();
    if(stalls){
        // Long captures keep only the frame's requesting thread plus actual
        // GCM completions. Include short receives to avoid censoring fast wakes.
        if(kind==1 && id==0x25c107e6){
            requester.store(GetCurrentThreadId());
            value=GetCurrentProcessorNumber();
        }
        // Retain all PUT stores (2), including those outside the main PPU.
        if(kind==6 || kind==7){
            if(value!=0x53505501 || (kind==7 && GetCurrentThreadId()!=requester.load()))return;
        }else if(kind<8 && kind!=2 && (kind>1 || GetCurrentThreadId()!=requester.load()))return;
        // Keep async submit/start (8) and task lifetime (9) on worker threads.
        // Enqueue (6) can then be assigned to its actual producer.
        if(kind==1 && id!=0x25c107e6 && id!=0x0d3c22ce)return;
        if(kind==0 && id!=130 && id!=141)return;
    }
    // Preserve short RESC calls, SPURS submissions, PUT stores and chain spans.
    if(!stalls && kind<=1 && end-start<threshold &&
       !(kind==1 && (id==0x25c107e6 || id==0x0d3c22ce || id==0xf31731bb))) return;
    unsigned i=count.fetch_add(1,std::memory_order_relaxed);
    if(i>=capacity)return;
    auto& e=events[i];
    e.start=start;e.stop=end;e.kind=kind;e.id=id;e.lr=lr;e.value=value;
    e.tid=GetCurrentThreadId();e.flip=cellGcm_flip_request_count();
    e.ready.store(true,std::memory_order_release);
}
extern "C" void tp_window(unsigned flip){
    static int state;
    if(!state && !events){
        events=new(std::nothrow) Record[capacity]{};
        if(!events){state=3;fprintf(stderr,"[tp-trace-fail] event allocation\n");return;}
    }
    if(!state && flip>=(stalls?tp_stall_first-6:tp_detail_first-3)){
        LARGE_INTEGER hz;QueryPerformanceFrequency(&hz);
        threshold=hz.QuadPart/20000; // 50 us
        if(!stalls)fprintf(stderr,"[tp-detail] %u\n",tp_detail_first);
        state=1;
        enabled.store(true,std::memory_order_release);
    }
    if(state==1 && flip>=(stalls?tp_stall_first+1205:tp_detail_first+33)){
        enabled.store(false,std::memory_order_release);
        state=2;
    }
    // A multi-MB TSV can occupy the frame thread for an entire refresh.
    // The replay runner allows 60 more flips past the measurement window.
    static const unsigned dumpAfter=[](){
        const char *s=std::getenv("TP_SAMPLE_END");
        const unsigned end=s ? unsigned(std::atoi(s)) : 0;
        return end>=tp_detail_first+36 && end<=11960 ? end+8 : tp_detail_first+36;
    }();
    // A stall trace can be 80 MB. The fixed recording period may
    // finish before the replay's measured display window does. Allow
    // the last measured frame to present before writing either format.
    static const unsigned stallDumpAfter=[](){
        const char *s=std::getenv("TP_SAMPLE_END");
        const unsigned end=s ? unsigned(std::atoi(s)) : 0;
        const unsigned minimum=tp_stall_first+1210;
        return end<=11960 && end+8>minimum ? end+8 : minimum;
    }();
    if(state==2 && flip>=(stalls?stallDumpAfter:dumpAfter)){
        state=3;
        unsigned n=count.load();
        if(n>capacity){fprintf(stderr,"[tp-trace-fail] delivery %u of %u records\n",n,capacity);return;}
        FILE* out=fopen(stalls?"stalls.bin":"delivery.tsv","wb");
        if(!out){fprintf(stderr,"[tp-trace-fail] delivery path\n");return;}
        if(stalls){
            // Write fixed-size fields only, never expose padding/atomic state.
            struct Packet { int64_t a,b; unsigned tid,flip,kind,id,lr,value; };
            static_assert(sizeof(Packet)==40);
            Packet block[256];
            for(unsigned i=0;i<n;){
                unsigned j=0;
                for(;i<n && j<256;++i,++j){
                    auto& e=events[i];
                    if(!e.ready.load(std::memory_order_acquire)){
                        fprintf(stderr,"[tp-trace-fail] stall record incomplete\n");
                        fclose(out);return;
                    }
                    block[j]={e.start,e.stop,e.tid,e.flip,e.kind,e.id,e.lr,e.value};
                }
                if(fwrite(block,sizeof(Packet),j,out)!=j){
                    fprintf(stderr,"[tp-trace-fail] stall write incomplete\n");break;
                }
            }
            if(fclose(out))fprintf(stderr,"[tp-trace-fail] stall flush\n");
            fprintf(stderr,"[tp-stalls] records=%u\n",n);
            return;
        }
        fprintf(out,"start\tend\ttid\tflip\tkind\tid\tlr\tvalue\n");
        for(unsigned i=0;i<n;i++){
            auto& e=events[i];
            if(!e.ready.load(std::memory_order_acquire)){fprintf(stderr,"[tp-trace-fail] delivery write incomplete\n");break;}
            fprintf(out,"%lld\t%lld\t%u\t%u\t%u\t%u\t%u\t%u\n",e.start,e.stop,e.tid,e.flip,e.kind,e.id,e.lr,e.value);
        }
        if(fclose(out))fprintf(stderr,"[tp-trace-fail] delivery flush\n");
    }
}
