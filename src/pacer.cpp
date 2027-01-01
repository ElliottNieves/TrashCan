// Presentation only. The game queue has completed its existing fence when
// a snapshot is published. Never signal a guest event or advance guest time.
#define NOMINMAX
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_5.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <memory>
#include "delivery.h"
// Share the fullscreen monitor with resc.cpp. This header must stay
// outside the anonymous namespace so its inline variable has external linkage.
#include "refresh_hold.h"
#include "live_settings.h"
#include <objidl.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib,"gdiplus.lib")
// Producer only. Observe the immutable snapshot ID before releasing its slot.
// Neither the display thread nor a later read of the guest counter is involved.
extern "C" void tp_pose_published(unsigned id,int duplicate);
extern "C" int tp_menu_room();
extern "C" int tp_visible_fade();
extern "C" int tp_busy_pose();
extern "C" unsigned tp_visible_stage();
extern "C" int tp_menu_publish(unsigned id,int room);
using Microsoft::WRL::ComPtr;
namespace {
using Tick=long long;
// Same producer thread as the guest flip. Independent of guest counter reads.
thread_local Tick scheduledTick=0;
Tick now(){ LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart; }
using Tex=ID3D12Resource;
using List=ID3D12GraphicsCommandList;
static void transition(List* list,Tex* tex,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
    D3D12_RESOURCE_BARRIER b{};
    b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={tex,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
    list->ResourceBarrier(1,&b);
}
#include "display_filter.h"
#include "live_overlay.h"
#include "midpoint.h"
#include "pixel_check.h"
#include "pose_cadence.h"
#include "pose_recovery.h"
#include "pose_recover_split.h"
#include "view_schedule.h"
#include "present_wait.h"
#include "present_health.h"
static unsigned plannedViews=1;
struct Snapshot {
    ComPtr<Tex> tex,pose[TP_VIEW_LIMIT-1];
    uint64_t mask=0;
    ViewOrder order;
    bool hasPose=false;
    bool fade=false;
    bool pile=false;
    unsigned stage=0;
    int menuHz=0;
    unsigned id=0;
    Tick ready=0,tick=0;
};
struct Pacer {
    // Single producer and consumer. Two display references, three queued,
    // one recording. Keep quick one-tick menus and movies at their own rate.
    Snapshot frames[6];
    std::atomic<unsigned> freeMask{63};
    int writing=-1;
    int prior=-1;
    unsigned last=~0u;
    int fifo[4]{};
    std::atomic<unsigned> head{0},tail{0};
    std::atomic<bool> stopping{false},failed{false};
    HANDLE changed=nullptr,done=nullptr,timer=nullptr,thread=nullptr;
    ComPtr<ID3D12Device> dev;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<List> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<Tex> back[4];
    uint64_t sequence=0;
    Tick hz=0;
    bool bench=false,interpolate=false,poses=false;
    Midpoint midpoint;
    DisplayFilter filter;
    LiveOverlay overlay;
    bool quarters=false,vrr=false,unlimited=false;
    PresentLimit limit;
    std::atomic<unsigned> roomLimit{0};
    unsigned views=1;
    int selected=30;
    PixelCheck pixels;
    unsigned width=0,height=0,sceneWidth=0,sceneHeight=0;
    Tick waitBudget=0;
    unsigned reserveHold=0;
    bool liveInput=false;
    // Put completed game updates on screen sooner. Do not change the
    // guest latch, FIFO order, number of game steps, or either image.
    // Increase headroom after a near miss. Tighten it much more slowly
    // so contacts and input reversals never toggle between two delays.
    void adjustReserve(Tick margin,bool stage){
        // A one-blank delay in delivery can otherwise discard an already
        // rendered midpoint. Budget for it only in a recognised paired
        // scene. Slew in 0.25 ms steps, split over both presentations.
        if(margin<hz/250){
            waitBudget=std::min(hz*38/1000,waitBudget+hz/1000);
            reserveHold=45;
        }else if(stage && margin<hz/40){
            waitBudget=std::min(hz*38/1000,waitBudget+hz/4000);
        }else if(reserveHold){
            --reserveHold;
        }else if(margin>(stage?hz*29/1000:hz/100)){
            waitBudget=std::max(hz*18/1000,waitBudget-hz/4000);
        }
    }
    bool displayGuard=false;
    UINT lastBenchInterval=0;
    bool pileGuard=false;
    bool stageGuard=false;
    bool recoverSplit=false;
    Tick maxWake=0;
    PresentWait presentWait;
    PresentHealth health;
    PresentGap gapReport;
    ComPtr<IDXGIAdapter3> memoryAdapter;
    ~Pacer(){
        for(auto h:{changed,done,timer,thread})if(h)CloseHandle(h);
    }
    bool init(ID3D12Device *device, ID3D12CommandQueue *direct, IDXGISwapChain3 *chain,unsigned sw,unsigned sh){
        dev=device;queue=direct;swap=chain;
        sceneWidth=sw;sceneHeight=sh;
        LARGE_INTEGER f{};QueryPerformanceFrequency(&f);hz=f.QuadPart;
        bench=std::getenv("TP_GRID_BENCH")!=nullptr;
        displayGuard=std::getenv("TP_DISPLAY_GUARD")!=nullptr;
        if(auto option=std::getenv("TP_STAGE_PAIRS"))stageGuard=std::strcmp(option,"1")==0;
        if(auto option=std::getenv("TP_RECOVER_SPLIT"))recoverSplit=std::strcmp(option,"1")==0;
        if(auto option=std::getenv("TP_STALL_POSE"))pileGuard=std::strcmp(option,"1")==0;
        DXGI_SWAP_CHAIN_DESC1 desc{};
        if(FAILED(swap->GetDesc1(&desc)) || desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM || desc.BufferCount>4)return false;
        width=desc.Width;height=desc.Height;
        const bool tearing=(desc.Flags&DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING)!=0;
        vrr=tearing && tp_live::option("TP_VRR");
        const bool resize=width!=sceneWidth || height!=sceneHeight;
        if(!filter.init(dev.Get(),swap.Get(),width,height)){
            if(resize)return false; // CopyResource cannot resize an image.
            std::fprintf(stderr,"[tp-display] filter unavailable, using direct copy\n");
        }else if(filter.smaa || tp_live::interactive()){
            // Only the final display uses SMAA. Keep live selection free of
            // pipeline creation, and allocate the two large surfaces before
            // the first frame only when SMAA was requested at launch.
            filter.spatial.prepare(dev.Get(),sw,sh,filter.smaa);
        }
        for(unsigned i=0;i<desc.BufferCount;++i)
            if(FAILED(swap->GetBuffer(i,IID_PPV_ARGS(&back[i]))))return false;
        // The guest copy and extra pose banks must match the scene, not DXGI.
        auto d=back[0]->GetDesc();d.Flags=D3D12_RESOURCE_FLAG_NONE;
        d.Width=sceneWidth;d.Height=sceneHeight;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        for(auto& frame:frames)
            if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&frame.tex))))return false;
        if(FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator))) ||
           FAILED(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list))) ||
           FAILED(list->Close()) || FAILED(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;
        done=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        changed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
        presentWait.init(hz,displayGuard,timer && !std::getenv("TP_FIXED_PRESENT_WAIT"));
        if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
        if(!done || !changed || !timer || !pixels.init(dev.Get(),d,back[0]->GetDesc()))return false;
        poses=std::getenv("TP_POSE60")!=nullptr;
        views=poses?plannedViews:1;
        if(poses){
            for(unsigned b=1;b<views;b++){
                bool ok=true;
                for(auto &f:frames){
                    if(FAILED(dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,
                       D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(&f.pose[b-1])))){
                        ok=false;break;
                    }
                }
                if(!ok){
                    views=b&~1u;
                    if(views<2)return false;
                    for(auto &f:frames)for(unsigned j=views-1;j<b;j++)f.pose[j].Reset();
                    std::fprintf(stderr,"[tp-display] snapshot memory limited geometry to %u views\n",views);
                    break;
                }
            }
            quarters=views>=4;
            std::fprintf(stderr,"[tp-pose] geometry mode identity=%d\n",std::getenv("TP_POSE_IDENTITY")!=nullptr);
        }else if(std::getenv("TP_INTERPOLATE")){
            interpolate=midpoint.init(dev.Get(),d);
            if(!interpolate)std::fprintf(stderr,"[tp-midpoint] startup failed, keeping real frames only\n");
        }
        const int ceiling=std::min(1000,int(views)*30);
        selected=interpolate?60:std::min(tp_rates::requested(),ceiling);
        if(tp_rates::requested()>ceiling)
            std::fprintf(stderr,"[tp-display] memory limits target to %d FPS at %ux%u\n",ceiling,width,height);
        if(!overlay.init(dev.Get(),swap.Get(),width,height,ceiling,tearing,sceneHeight))
            std::fprintf(stderr,"[tp-overlay] unavailable, continuing with startup settings\n");
        // Start interactive geometry playback roughly a refresh earlier.
        // Retain the historical reserve for automated and 30 Hz playback.
        liveInput=poses && (bench ? std::getenv("TP_BENCH_LIVE_RESERVE") : std::getenv("TP_INTERACTIVE"));
        if(overlay.available || std::getenv("TP_ART_PRIME")){
            ComPtr<IDXGIFactory4> factory;
            if(SUCCEEDED(swap->GetParent(IID_PPV_ARGS(&factory))))
                factory->EnumAdapterByLuid(dev->GetAdapterLuid(),IID_PPV_ARGS(&memoryAdapter));
        }
        waitBudget=hz*(liveInput?22:poses?38:32)/1000;
        if(bench && poses && recoverSplit)std::fprintf(stderr,"[tp-recover-split] enabled=1\n");
        thread=CreateThread(nullptr,0,[](void *arg)->DWORD{
            static_cast<Pacer*>(arg)->loop();return 0;
        },this,0,nullptr);
        if(!thread)return false;
        std::fprintf(stderr,"[resolution] D3D12 surface=%ux%u swapchain=%ux%u\n",sceneWidth,sceneHeight,width,height);
        std::fprintf(stderr,"[tp-pacer] output=%u hz=%lld size=%ux%u\n",unsigned(selected),hz,width,height);
        return true;
    }
    void recycle(int i){if(i>=0)freeMask.fetch_or(1u<<i);}
    Tex* acquire(unsigned id) {
        if(failed)return nullptr;
        if(writing<0){
            auto mask=freeMask.load();
            if(!mask)return nullptr;
            writing=__builtin_ctz(mask);
            freeMask.fetch_and(~(1u<<writing));
        }
        frames[writing].id=id;
        frames[writing].mask=0;
        frames[writing].hasPose=false;
        return frames[writing].tex.Get();
    }
    HRESULT publish(){
        if(failed || writing<0)return E_FAIL;
        auto& frame=frames[writing];
        if(frame.id==last){
            if(poses && frame.hasPose)tp_pose_published(frame.id,1);
            recycle(writing);writing=-1;return S_OK;
        }
        last=frame.id;
        frame.ready=now();
        if(poses)frame.order=tp_planner.plan;
        frame.tick=scheduledTick;
        frame.fade=poses && frame.hasPose && tp_visible_fade();
        frame.menuHz=poses ? tp_menu_publish(frame.id,frame.hasPose ? tp_menu_room():0) : 0;
        frame.stage=(stageGuard || recoverSplit) && poses && frame.hasPose && !frame.menuHz ? tp_visible_stage():0;
        if(poses){
            // Only switch the planner to 60 Hz after actual consecutive
            // single ticks. Do not let one jittery paired latch halve the rate.
            static unsigned previousId=~0u,singles=0;
            static Tick previousTick=0;
            Tick delta=frame.tick-previousTick;
            singles=(frame.id==previousId+1 && delta>=hz/80 && delta<=hz/48)?singles+1:0;
            tp_planner.inRoom=frame.menuHz==30;
            tp_planner.cadence(frame.menuHz?unsigned(frame.menuHz):singles>=3?60:30);
            previousId=frame.id;previousTick=frame.tick;
        }
        frame.pile=pileGuard && poses && frame.hasPose && !frame.menuHz && tp_busy_pose();
        if(poses && !frame.menuHz && tp_at_paired_latch(frame.id))frame.tick-=hz/60;
        unsigned pos=tail.load();
        if(pos-head.load()>=3){
            if(bench)std::fprintf(stderr,"[tp-superseded] %u\n",frame.id);
            recycle(writing);
        }else{
            if(poses && frame.hasPose)tp_pose_published(frame.id,0);
            fifo[pos&3]=writing;
            tail.store(pos+1);
            SetEvent(changed);
        }
        writing=-1;
        return S_OK;
    }
    void waitUntil(Tick target,bool sleepOnly=false){
        // The menu has short CPU bursts at the same phase as the timer.
        // Keep only the end of the wait active. Never block a guest thread.
        const Tick guard=presentWait.guard;
        for(;;){
            Tick remain=target-now();
            if(remain<=0 || stopping)return;
            if(remain>guard+hz/4000){
                LARGE_INTEGER due{};
                due.QuadPart=-(remain-guard)*10000000/hz;
                if(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)){
                    const DWORD result=WaitForSingleObject(timer,50);
                    const Tick wake=now();
                    if(result==WAIT_OBJECT_0)presentWait.woke(wake-(target-guard));
                    if(bench)maxWake=std::max(maxWake,wake-target);
                    continue;
                }
            }
            if(sleepOnly)return;
            YieldProcessor();
        }
    }
    bool finish(Tick target,Tick& slept){
        if(FAILED(list->Close()))return false;
        ID3D12CommandList* cmds[]={list.Get()};
        queue->ExecuteCommandLists(1,cmds);
        if(FAILED(queue->Signal(fence.Get(),++sequence)))return false;
        // Most copies finish well inside the scheduled sleep. Let the GPU
        // work during that sleep instead of requesting an extra wakeup.
        // Still check the exact fence before Present, readback or reuse.
        static const bool early=[] {
            const char *s=std::getenv("TP_EARLY_DISPLAY_FENCE");
            return s && std::strcmp(s,"1")==0;
        }();
        if(!unlimited && !early){
            const Tick begin=now();
            if(target-begin>presentWait.guard+hz/4000){
                waitUntil(target,true);
                slept=now()-begin;
            }
        }
        const auto completed=fence->GetCompletedValue();
        if(bench){
            ++copies;
            if(slept)++overlap;
            if(completed<sequence)++copyWaits;
            if(!(copies%240))
                std::fprintf(stderr,"[tp-display-fences] copies=%u overlapped=%u waits=%u\n",copies,overlap,copyWaits);
        }
        if(completed>=sequence)return completed==sequence;
        return SUCCEEDED(fence->SetEventOnCompletion(sequence,done)) &&
               WaitForSingleObject(done,3000)==WAIT_OBJECT_0 && fence->GetCompletedValue()==sequence;
    }
    unsigned copies=0,overlap=0,copyWaits=0;
    // Refresh statistics are an optional benchmark observation. Some
    // desktop states block in DXGI for hundreds of ms without returning
    // counts. Stop probing after a stall, leaving Present and fences intact.
    bool refreshQueries=true;
    unsigned missingStats=0, slowDisplays=0;
    bool present(int index,Tick due,bool mid,bool split=false,UINT interval=1,unsigned bank=1){
        const Tick started=bench || overlay.available ? now():0;
        auto& s=frames[index];
        if(FAILED(allocator->Reset()) || FAILED(list->Reset(allocator.Get(),nullptr)))return false;
        auto bb=back[swap->GetCurrentBackBufferIndex()].Get();
        auto src=!mid ? s.tex.Get() : poses ? s.pose[bank-1].Get() :
            midpoint.encode(list.Get(),frames[prior].tex.Get(),s.tex.Get());
        if(overlay.available){
            auto& live=tp_live::state();
            const int aa=live.aa.load(std::memory_order_relaxed);
            filter.fxaa=aa==1;filter.smaa=aa==3;
            vrr=live.vrrSupport && live.vrr;
        }
        const auto canvas=filter.clientCanvas();
        if(!filter.draw(dev.Get(),list.Get(),src,bb,sceneWidth,sceneHeight,canvas)){
            if(width!=sceneWidth || height!=sceneHeight)return false;
            transition(list.Get(),bb,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST);
            transition(list.Get(),src,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
            list->CopyResource(bb,src);
            transition(list.Get(),src,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);
            transition(list.Get(),bb,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PRESENT);
        }
        overlay.draw(dev.Get(),list.Get(),bb,canvas);
        const bool inspect=pixels.want(s.id) && prior>=0;
        if(inspect)pixels.read(list.Get(),frames[prior].tex.Get(),s.tex.Get(),bb,src,canvas);
        const Tick recorded=bench?now():0;
        Tick slept=0;
        if(!finish(due,slept))return false;
        auto prepared=now();
        if(bench && prepared-started-slept>hz/40 && slowDisplays++<10)
            std::fprintf(stderr,"[tp-display-delay] id=%u mid=%d record_us=%lld fence_submit_us=%lld\n",
                s.id,int(mid),(recorded-started)*1000000/hz,(prepared-recorded-slept)*1000000/hz);
        if(!unlimited)waitUntil(due);
        if(stopping)return true;
        Tick submitted=now();
        const bool tearing=vrr || (unlimited && tp_live::state().vrrSupport);
        HRESULT hr=swap->Present((unlimited || vrr)?0:interval,tearing?DXGI_PRESENT_ALLOW_TEARING:0);
        if(tearing && hr==DXGI_ERROR_INVALID_CALL){
            vrr=false;
            tp_live::state().vrrSupport=false;tp_live::state().vrr=false;++tp_live::state().revision;
            hr=swap->Present(unlimited?0:interval,0);
        }
        Tick returned=now();
        if(s.order.rate==120 && views==4){
            const unsigned measured=limit.observe(returned,returned-submitted,hz);
            if(measured!=roomLimit.load(std::memory_order_relaxed)){
                roomLimit.store(measured,std::memory_order_relaxed);
                if(bench)std::fprintf(stderr,"[tp-room-limit] id=%u measured=%u\n",s.id,measured);
            }
        }else if(limit.last){
            limit={};roomLimit.store(0,std::memory_order_relaxed);
        }
        overlay.completed(s.id,returned,hz,hr);
        if(overlay.available){
            auto& snapshot=tp_live::state();
            if(hr==S_OK && !snapshot.open){
                snapshot.reportStage=s.stage;
                snapshot.reportFlip=s.id;
            }
            if(gapReport.observe(hr==S_OK,s.hasPose,hz,s.ready,started+slept,prepared,submitted,returned)){
                const auto& m=gapReport.sample;
                const auto& live=tp_live::state();
                std::fprintf(stderr,"[tp-gap] id=%u stage=%u menu_hz=%d settings=%d aa=%d target=%d "
                    "gap_ms=%.2f source_wait_ms=%.2f display_work_ms=%.2f present_ms=%.2f\n",
                    s.id,s.stage,s.menuHz,int(live.open.load()),live.aa.load(),live.rate.load(),
                    m.gapMs,m.sourceWaitMs,m.displayMs,m.presentMs);
            }
            if(hr!=S_OK || !s.hasPose || s.order.rate<0)health.previous=0;
            else if(health.observe(s.id,s.order.rate,hz,s.ready,due,started+slept,prepared,submitted,returned)){
                // Query memory only on a sustained slowdown. Copy includes
                // the display queue fence. Neither interval measures GPU time.
                DXGI_QUERY_VIDEO_MEMORY_INFO mem{};
                if(memoryAdapter)memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&mem);
                const auto& m=health.sample;
                const auto& live=tp_live::state();
                std::fprintf(stderr,"[tp-slow] id=%u stage=%u menu_hz=%d settings=%d aa=%d target=%d "
                    "fps=%.2f source_hz=%.2f peak_ms=%.2f late_source=%u/%u "
                    "display_work_ms=%.2f present_ms=%.2f vram_mib=%llu budget_mib=%llu\n",
                    s.id,s.stage,s.menuHz,int(live.open.load()),live.aa.load(),s.order.rate,
                    m.fps,m.sourceHz,m.peakMs,m.late,m.frames,m.copyMs,m.presentMs,
                    mem.CurrentUsage>>20,mem.Budget>>20);
            }
        }
        if(bench && lastBenchInterval!=interval){
            std::fprintf(stderr,"[tp-sync] %u %d %u\n",s.id,int(mid),interval);
            lastBenchInterval=interval;
        }
        if(FAILED(hr) || (inspect && !pixels.compare(s.id,mid)))return false;
        if(bench)std::fprintf(stderr,"[tp-output] %u %d %lld %lld %lld %lld %lld %ld\n",
            s.id,int(mid),s.ready,due,prepared,submitted,returned,long(hr));
        // A recovered midpoint can already be late when its copy finishes.
        // Keep its original target in tp-output and isolate timer lateness here.
        const Tick wakeFrom=split ? std::max(due,prepared-slept) : due;
        if(bench && submitted-wakeFrom>hz/1000)
            std::fprintf(stderr,"[tp-wake] %u %d late_us=%lld timer_late_us=%lld core=%lu\n",
                s.id,int(mid),(submitted-wakeFrom)*1000000/hz,maxWake*1000000/hz,GetCurrentProcessorNumber());
        maxWake=0;
        if(bench && refreshQueries){
            UINT sent=0;
            DXGI_FRAME_STATISTICS stats{};
            const Tick query=now();
            const HRESULT countHr=swap->GetLastPresentCount(&sent);
            const Tick gotCount=now();
            const HRESULT statsHr=SUCCEEDED(countHr)?swap->GetFrameStatistics(&stats):countHr;
            const Tick gotStats=now();
            if(SUCCEEDED(statsHr) && stats.PresentCount && stats.PresentRefreshCount){
                missingStats=0;
                std::fprintf(stderr,"[tp-refresh] %u %d %u %u %u %u %lld\n",s.id,int(mid),sent,
                    stats.PresentCount,stats.PresentRefreshCount,stats.SyncRefreshCount,stats.SyncQPCTime.QuadPart);
            }else ++missingStats;
            if(gotStats-query>hz/50 || missingStats>=120){
                refreshQueries=false;
                std::fprintf(stderr,"[tp-refresh-unavailable] id=%u count_us=%lld stats_us=%lld count_hr=%08lx stats_hr=%08lx missing=%u\n",
                    s.id,(gotCount-query)*1000000/hz,(gotStats-gotCount)*1000000/hz,(unsigned long)countHr,(unsigned long)statsHr,missingStats);
            }
        }
        return true;
    }
    bool presentOrder(int index,Tick target,Tick span,bool continuous){
        const auto &s=frames[index];
        // Breaks in history, movies and loading holds retain the real draw.
        if(!continuous || !s.hasPose || s.order.rate<0 || span<hz/100 || span>hz/16)
            return present(index,target,false);
        const auto &plan=s.order;
        for(unsigned k=0;k<plan.count && !stopping;k++){
            const unsigned b=plan.sequence[k].bank;
            if(b>=views || (b && !(s.mask&(uint64_t(1)<<(b-1)))))continue;
            const Tick due=target-span+Tick(double(span)*plan.sequence[k].t+.5);
            // Skip expired intermediate deadlines, always preserve the last
            // sample. Never inflate the counter by resending a previous pose.
            if(!unlimited && k+1<plan.count && now()>due+hz/(2*plan.rate))continue;
            if(!present(index,due,b!=0,true,1,b))return false;
        }
        return true;
    }
    void loop(){
        SetThreadDescription(GetCurrentThread(),L"TrashCan display");
        SetThreadPriority(GetCurrentThread(),displayGuard?THREAD_PRIORITY_HIGHEST:THREAD_PRIORITY_ABOVE_NORMAL);
        Tick phase=0,previousGap=0;
        unsigned pairs=0;
        const bool legacyMenu=std::getenv("TP_LEGACY_MENU_CADENCE")!=nullptr;
        const bool traceMenu=bench && std::getenv("TP_TRACE_MENU")!=nullptr;
        while(!stopping){
            unsigned pos=head.load();
            if(pos==tail.load()){WaitForSingleObject(changed,200);continue;}
            int i=fifo[pos&3];
            head.store(pos+1);
            const auto& s=frames[i];
            Tick next=s.tick ? s.tick : s.ready;
            const bool continuous=prior>=0 && s.id==frames[prior].id+1;
            // Ready times can straddle a VBlank. Absorb a one-tick slip
            // using the display reserve. Refill it over the next ~50
            // intervals instead of a 50 ms hitch. Follow genuine single
            // ticks and larger discontinuities immediately.
            Tick expected=phase+hz/30;
            // The clock can cross a tick in either direction. Smooth an
            // early tick only after a run of pairs and a two-tick source
            // interval. A real switch to single ticks has to pass through.
            const Tick gap=continuous?s.ready-frames[prior].ready:0;
            const bool inScene=poses && s.hasPose && continuous && pairs>=3 &&
                tp_pose_continuation(gap,previousGap,hz);

            const bool stagePair=stageGuard && continuous && s.stage && !inScene &&
                tp_stage_pair(s.stage,frames[prior].stage,pairs,gap,previousGap,hz);
            bool earlyPose=(inScene || stagePair) && next>=expected-hz/48;
            // Only inspect an already published snapshot. The producer
            // cannot reuse that slot until this consumer recycles it.
            if(earlyPose && next<expected-hz/120 && tail.load()!=pos+1){
                const auto& after=frames[fifo[(pos+1)&3]];
                if(!legacyMenu && after.id==s.id+1 && s.tick && after.tick &&
                   tp_pose_tick_occupied(next,expected,after.tick,hz)){
                    earlyPose=false;
                    if(traceMenu)std::fprintf(stderr,"[tp-menu-tick] id=%u tick=%lld following=%lld expected=%lld\n",
                                               s.id,next,after.tick,expected);
                }
            }
            if(bench && earlyPose && stagePair && next<expected-hz/120)
                std::fprintf(stderr,"[tp-stage-pair] id=%u delta=%lld prior=%lld\n",s.id,gap,previousGap);
            Tick lateShift=inScene && next>expected ?
                tp_pose_late_shift(expected+waitBudget-s.ready,hz):0;
            if(!lateShift && continuous && s.pile && frames[prior].pile){
                lateShift=tp_pile_shift(1,pairs,gap,previousGap,next-expected,
                                        expected+waitBudget-s.ready,hz);
                if(bench && lateShift)
                    std::fprintf(stderr,"[tp-pile] id=%u source_us=%lld correction_us=%lld\n",
                                 s.id,gap*1000000/hz,lateShift*1000000/hz);
            }
            Tick recovery=0;
            if(continuous && s.menuHz && s.menuHz==frames[prior].menuHz){
                const Tick regular=phase+hz/s.menuHz;
                const Tick adjust=(!legacyMenu && s.hasPose && frames[prior].hasPose) ?
                    tp_room_late_shift(s.menuHz,pairs,gap,next-regular,regular+waitBudget-s.ready,hz) : -1;
                if(adjust>=0){
                    next=expected=regular+adjust;
                    if(traceMenu && adjust)
                        std::fprintf(stderr,"[tp-room-recovery] id=%u delta_us=%lld\n",
                                     s.id,adjust*1000000/hz);
                }else if(s.ready<=regular+waitBudget && next<=regular+hz/30 &&
                         next>=regular-hz/30)next=regular;
            }else if(lateShift){
                expected+=lateShift;
                next=expected;
            }else if(continuous && pairs>=2 && (next>=expected-hz/120 || earlyPose) &&
               s.ready<=expected+waitBudget+hz/60){
                Tick error=next-expected;
                if(poses)recovery=tp_pose_recover(error,expected+waitBudget-s.ready,hz);
                expected+=recovery;
                next=expected+std::clamp(next-expected,-hz/3000,hz/3000);
            }
            if(continuous && poses && displayGuard && next<phase+hz/120)
                next=tp_endpoint_floor(next,phase,hz);
            const bool doubleTick=continuous && std::abs(next-expected)<hz/120;
            pairs=doubleTick ? pairs+1 : 0;
            const Tick slowLead=poses && s.hasPose && continuous && !doubleTick ?
                tp_slow_pose_lead(next-phase,gap,previousGap,hz) : 0;
            const Tick previousReserve=waitBudget;
            if(liveInput && s.hasPose && !s.menuHz && !s.fade && doubleTick && pairs>=3)
                adjustReserve(next+waitBudget-s.ready,s.stage && s.stage==frames[prior].stage);
            Tick lead=slowLead ? slowLead : tp_recovery_lead(recoverSplit,
                inScene && doubleTick,s.stage,continuous ? frames[prior].stage : 0,
                recovery,next-phase,hz);
            // The white overlay advances by half a step. Split the actual
            // display interval equally, including a menu cadence correction
            // or an adjustment of the live presentation reserve.
            const Tick span=next-phase+(waitBudget-previousReserve);
            // A missed retrace can make a fade step span three ticks,
            // especially on entry to pause. The measured alpha change
            // is still continuous even when the scene cadence is not.
            const bool fadeStep=continuous && s.fade && span>=hz/40 && span<=hz/18;
            if(fadeStep || (doubleTick && waitBudget!=previousReserve &&
                            span>=hz/40 && span<=hz/24))lead=span/2;
            previousGap=gap;
            phase=next;
            // The earliest high-rate sample can be almost a full guest
            // interval before the endpoint. Preserve legacy 60/120 latency.
            const Tick leadTime=views>4?hz/30:quarters?hz/40:(interpolate || poses)?hz/60:0;
            Tick target=next+waitBudget+leadTime;
            // A live limit changes presentation only, at an endpoint boundary.
            // Keep resource banks and motion history valid when raising it again.
            const int liveRate=poses && s.hasPose && s.order.rate>=0?s.order.rate:
                               overlay.available?tp_live::state().rate.load():selected;
            unlimited=liveRate==0;
            const bool planned=poses && liveRate!=60 && (liveRate!=30 || span<hz/48) &&
                               (liveRate!=120 || views!=4);
            if(planned){
                if(!presentOrder(i,target,span,continuous)){
                    failed=true;
                    std::fprintf(stderr,"[d3d-fail] custom presentation failed at %u device=%08lx\n",
                        s.id,(unsigned long)dev->GetDeviceRemovedReason());
                    return;
                }
                recycle(prior);prior=i;continue;
            }
            const bool fast=quarters && liveRate==120;
            const bool generate=liveRate>=60 && (interpolate || (poses && s.hasPose)) && (doubleTick || slowLead || fadeStep) &&
                (now()<target-hz/100 || (poses && pixels.dump));
            // Use one decision for the pair. A late producer, slow pose,
            // queued catch-up, single-tick UI or display change retains
            // the normal one-refresh minimum. Never change guest timing.
            const UINT interval=(fast || vrr)?1 : ::tp_refresh::interval(
                displayGuard && poses && !s.menuHz && generate,
                doubleTick && pairs>=3 && !slowLead,tail.load()-(pos+1));
            // Paired source ticks have three additional geometry samples.
            // A one-tick menu only needs the centre sample. Skip expired
            // intermediate deadlines after a stall or on slower monitors.
            const bool four=fast && generate && s.mask==7 &&
                            (fadeStep || (doubleTick && span>=hz/40 && span<=hz/24));
            const bool two=fast && !doubleTick && !slowLead && continuous && s.hasPose &&
                           span>=hz/80 && span<=hz/48;
            if(four || two)lead=span/2;
            const bool thirds=four && s.order.thirds;
            const Tick centre=target-lead;
            if(traceMenu && thirds)std::fprintf(stderr,"[tp-room-thirds] id=%u\n",s.id);
            if(traceMenu && (s.fade || (s.id>=835 && s.id<=1080)))
                std::fprintf(stderr,"[tp-ramp] id=%u fade=%d room=%d span=%lld mask=%llu next=%d lead=%lld\n",
                    s.id,int(s.fade),s.menuHz,span,(unsigned long long)s.mask,thirds?3:four?4:(generate||two)?2:1,target-now());
            if((four && now()<target-(thirds?span/2:5*span/8) &&
                !present(i,target-(thirds?2*span/3:3*span/4),true,true,1,2)) ||
               (!thirds && (generate || two) && (!fast || now()<centre+hz/250) &&
                !present(i,centre,true,!slowLead && lead!=hz/60,interval)) ||
               (four && now()<target-(thirds?span/6:span/8) &&
                !present(i,target-(thirds?span/3:span/4),true,true,1,3)) ||
               !present(i,target,false,false,interval)){
                failed=true;
                std::fprintf(stderr,"[d3d-fail] paced presentation failed at %u device=%08lx\n",s.id,(unsigned long)dev->GetDeviceRemovedReason());
                return;
            }
            recycle(prior);
            prior=i;
        }
    }
};
Pacer* output=nullptr;
}
extern "C" void tp_pace_clock(long long qpc){
    scheduledTick=qpc;
    tp_deadline_time(qpc);
    // Same QPC domain as the delivery trace. Distinguish a delayed
    // invocation of the emulated clock from a late flip request.
    const Tick stamp=tp_stamp();
    if(stamp)tp_record(stamp,32,0,unsigned(qpc>>32),unsigned(qpc));
}
extern "C" void tp_output_extent(unsigned *w,unsigned *h){
    if(!std::getenv("TP_PACE30"))return;
    int x=tp_controls::envInt("TP_OUTPUT_WIDTH",960,7680,0);
    int y=tp_controls::envInt("TP_OUTPUT_HEIGHT",540,2400,0);
    if(x && y){*w=unsigned(x);*h=unsigned(y);}
}
extern "C" int tp_pace_init(void* device,void* queue,void* swap,unsigned sw,unsigned sh){
    if(output)return 1;
    if(!std::getenv("TP_PACE30"))return 0;
    auto p=std::make_unique<Pacer>();
    if(p->init(static_cast<ID3D12Device*>(device),static_cast<ID3D12CommandQueue*>(queue),
               static_cast<IDXGISwapChain3*>(swap),sw,sh)){
        output=p.release();return 1;
    }
    std::fprintf(stderr,"[tp-pacer] disabled after initialization failure\n");
    return 0;
}
extern "C" int tp_live_lens(){return tp_live::state().lens.load(std::memory_order_relaxed);}
extern "C" int tp_pose_active(){return output && output->poses;}
extern "C" int tp_menu_spare(unsigned mib){
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if(!output || !output->memoryAdapter ||
       FAILED(output->memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)))
        return 0;
    // Leave room for the initial stage targets and Windows. No speculative
    // allocation on a device with a small or unknown remaining budget.
    return info.Budget>info.CurrentUsage && info.Budget-info.CurrentUsage>=(uint64_t(mib)<<20);
}
extern "C" int tp_menu_upload_budget(){return tp_menu_spare(1024);}
extern "C" void* tp_pace_surface(unsigned id){return output?output->acquire(id):nullptr;}
// Reserve one complete set of render targets per independently drawn pose.
// Account for the six output slots per bank and leave space for the game,
// driver, texture cache and other applications. Never change guest memory.
extern "C" unsigned tp_choose_views(void *factory,void *device,unsigned w,unsigned h){
    const int rate=tp_rates::requested();
    // Always reserve midpoint and endpoint. Non-integral ratios need
    // spare slots on intervals containing neither of those timestamps.
    const unsigned want=rate?std::max(2u,2u*((unsigned(rate)+59u)/60u)+(rate%30?2u:0u)):TP_VIEW_LIMIT;
    plannedViews=want;
    if(want>2){
        ComPtr<IDXGIAdapter3> adapter;
        DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
        const LUID id=static_cast<ID3D12Device*>(device)->GetAdapterLuid();
        if(SUCCEEDED(static_cast<IDXGIFactory4*>(factory)->EnumAdapterByLuid(id,IID_PPV_ARGS(&adapter))) &&
           SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&memory)) && memory.Budget){
            const uint64_t freeBytes=memory.Budget>memory.CurrentUsage?memory.Budget-memory.CurrentUsage:0;
            plannedViews=tp_rates::fitViews(want,w,h,tp_live::msaa(),freeBytes);
            if(plannedViews<want)
                std::fprintf(stderr,"[tp-display] local memory available=%llu MiB at %ux%u\n",
                             (unsigned long long)(freeBytes>>20),w,h);
        }else plannedViews=std::min(want,8u);
    }
    std::fprintf(stderr,"[tp-display] request=%d views=%u requested_views=%u\n",
                 rate,plannedViews,want);
    return plannedViews;
}
extern "C" void tp_prepare_views(unsigned views,float *ratios){
    auto &s=tp_live::state();
    const int rate=s.ready?s.rate.load():output?output->selected:120;
    tp_planner.prepare(rate,views,ratios);
    const unsigned limit=output && rate==120 && views==4 && tp_planner.inRoom ?
        output->roomLimit.load(std::memory_order_relaxed) : 0;
    tp_planner.plan.thirds=tp_planner.roomSamples.prepare(limit,ratios);
}
extern "C" unsigned tp_swap_flags(void *factory){
    if((!tp_live::interactive() && !std::getenv("TP_VRR")) || !std::getenv("TP_PACE30"))return 0;
    ComPtr<IDXGIFactory5> dxgi;
    BOOL ok=FALSE;
    if(SUCCEEDED(static_cast<IUnknown*>(factory)->QueryInterface(IID_PPV_ARGS(&dxgi))) &&
       SUCCEEDED(dxgi->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&ok,sizeof ok)) && ok)
        return DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    std::fprintf(stderr,"[tp-display] VRR presentation unsupported, keeping VSync\n");
    return 0;
}
extern "C" unsigned tp_active_views(){return output?output->views:1u;}
extern "C" void *tp_pace_extra(unsigned bank){
    if(!output || !output->poses || output->writing<0)return nullptr;
    auto& slot=output->frames[output->writing];
    if(!bank || bank>=output->views || !tp_planner.plan.copyBank(bank,output->views))return nullptr;
    slot.mask|=uint64_t(1)<<(bank-1);
    slot.hasPose=(slot.mask&1)!=0;
    return slot.pose[bank-1].Get();
}
extern "C" long tp_pace_publish(){return output?output->publish():E_FAIL;}
extern "C" void tp_pace_stop(){
    auto* p=output;if(!p)return;
    p->stopping=true;SetEvent(p->changed);
    if(WaitForSingleObject(p->thread,4000)==WAIT_OBJECT_0){output=nullptr;delete p;}
    else std::fprintf(stderr,"[d3d-fail] presentation thread shutdown timed out\n");
}

#include "scene_msaa.h"
