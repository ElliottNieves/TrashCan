#include "delivery.h"
// Alternate engine integration following runtime/ppu/tests/boot_main.cpp.
// Keep the original template path available as a control.
extern "C" {
unsigned cellGcm_flip_request_count(void);
void cellGcm_fifo_kick_wait(unsigned);
unsigned tp_fifo_delay(unsigned);
void cellGcm_rsx_process_fifo(void);
int rsx_d3d12_backend_init(uint32_t,uint32_t,const char*);
void rsx_d3d12_backend_present();
int rsx_d3d12_backend_pump_messages();
void tp_output_extent(unsigned*,unsigned*);
int rsx_null_backend_init(uint32_t,uint32_t,const char*);
void* rsx_null_backend_get_hwnd();
void rsx_null_backend_suppress_present(int);
int rsx_null_backend_pump_messages();
int rsx_live_draw_enabled();
int rsx_live_draw_init(void*,uint32_t,uint32_t,
    const uint8_t*(*)(void*,uint32_t,uint32_t,uint32_t),void*);
void rsx_live_draw_present(uint32_t);
uint32_t cellGcmGetCurrentDisplayBufferId();
uint32_t cellGcmResolveLocated(int,uint32_t);
uint32_t cellGcmResolveIO(uint32_t);
}
namespace tp_render {
// Only the frame-clock thread writes these counters. Times overlap SPURS.
static bool profile=false;
static bool timeline=false;
static LONGLONG first,waits,drains;
static void span(const char *name,LONGLONG start,LONGLONG stop) {
    unsigned fc=cellGcm_flip_request_count();
    if(fc-tp_detail_first<30u && stop>start)
        std::fprintf(stderr,"[tp-span] %u %lu %s %lld %lld\n",fc,GetCurrentThreadId(),name,start,stop);
}
static LONGLONG idle,drain,display;
static unsigned polls,presents;
static LONGLONG ticks() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
// CPU-side intervals between completed present calls. These do not measure
// display scanout. Guest timing and vblank delivery are left to the runtime.
static void record_present(LONGLONG now) {
    static LONGLONG last,periods[120];
    static unsigned count;
    if(last) periods[count++]=now-last;
    last=now;
    if(count<120)return;
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    std::qsort(periods,count,sizeof(periods[0]),[](const void *a,const void *b){
        LONGLONG x=*(const LONGLONG*)a,y=*(const LONGLONG*)b;
        return (x>y)-(x<y);
    });
    double ms=1000.0/hz.QuadPart;
    std::fprintf(stderr,"[frame-time] presents=%u..%u median=%.2f p95=%.2f p99=%.2f max=%.2f ms\n",
        presents-count,presents,periods[59]*ms,periods[113]*ms,periods[118]*ms,periods[119]*ms);
    count=0;
}
static bool live=false;
static bool borderless=false;
static WINDOWPLACEMENT restore{sizeof(WINDOWPLACEMENT)};
static LONG_PTR saved_style;
static void toggle(HWND window) {
    if (!borderless) {
        MONITORINFO info{sizeof(MONITORINFO)};
        if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info) ||
           !GetWindowPlacement(window,&restore)) return;
        saved_style=GetWindowLongPtrW(window,GWL_STYLE);
        SetWindowLongPtrW(window,GWL_STYLE,(saved_style&~WS_OVERLAPPEDWINDOW)|WS_POPUP);
        RECT r=info.rcMonitor;
        SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,
                     SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
    } else {
        SetWindowLongPtrW(window,GWL_STYLE,saved_style);
        SetWindowPlacement(window,&restore);
        SetWindowPos(window,nullptr,0,0,0,0,
                     SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
    }
    borderless=!borderless;
}
static const uint8_t* address(void*,uint32_t loc,uint32_t off,uint32_t bytes) {
    uint32_t ea=loc ? cellGcmResolveIO(off) : cellGcmResolveLocated(1,off);
    if(loc && !ea)ea=cellGcmResolveLocated(0,off);
    if(!vm_base || !ea || ea==UINT32_MAX || uint64_t(ea)+bytes>(1ull<<32))return nullptr;
    return vm_base+ea;
}
}
void tp_fullscreen(HWND window){
    if(!tp_render::live)return;
    tp_render::toggle(window);
    tp_live::state().fullscreen=tp_render::borderless;
    ++tp_live::state().revision;
    const bool paired=tp_render::borderless && std::getenv("TP_POSE60") &&
                      !std::getenv("TP_LEGACY_REFRESH_HOLD");
    tp_refresh::fullscreen(window,paired);
    if(paired)std::fprintf(stderr,"[tp-display] fullscreen paired interval=%u\n",tp_refresh::interval(true,true,0));
}
extern "C" void tp_fifo_wait(unsigned ms){
    ms=tp_fifo_delay(ms);
    static const bool stalls=std::getenv("TP_STALLS")!=nullptr;
    LONGLONG stall_begin=stalls?tp_stamp():0;
    LONGLONG before=tp_render::profile?tp_render::ticks():0;
    cellGcm_fifo_kick_wait(ms);
    if(stall_begin)tp_record(stall_begin,24,0,0,ms);
    if(tp_render::profile) {
        LONGLONG end=tp_render::ticks();
        tp_render::idle+=end-before;
        if(tp_render::timeline){
            tp_render::waits+=end-before;
            tp_render::span("FIFOwait",before,end);
        }
        ++tp_render::polls;
    }
}
extern "C" void tp_fifo_drain(){
    static const bool stalls=std::getenv("TP_STALLS")!=nullptr;
    LONGLONG stall_begin=stalls?tp_stamp():0;
    LONGLONG before=tp_render::profile?tp_render::ticks():0;
    cellGcm_rsx_process_fifo();
    if(stall_begin)tp_record(stall_begin,17,0,0,0);
    if(tp_render::profile){
        LONGLONG end=tp_render::ticks();
        tp_render::drain+=end-before;
        if(tp_render::timeline){
            tp_render::drains+=end-before;
            tp_render::span("FIFOdrain",before,end);
        }
    }
}
extern "C" int tp_backend_init(uint32_t w,uint32_t h,const char* title) {
    if(!std::getenv("TP_LIVE_ENGINE"))return rsx_d3d12_backend_init(w,h,title);
#if defined(PROCESS_POWER_THROTTLING_EXECUTION_SPEED)
    // Keep a hidden benchmark from silently switching Windows power class.
    // This affects just this process. Leave affinity and timer policy alone.
    if(std::getenv("TP_GRID_BENCH")) {
        PROCESS_POWER_THROTTLING_STATE qos{};
        qos.Version=PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        qos.ControlMask=PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
        BOOL ok=SetProcessInformation(GetCurrentProcess(),ProcessPowerThrottling,&qos,sizeof(qos));
        std::fprintf(stderr,"[grid] benchmark execution speed request=%d\n",int(ok));
    }
#endif
    // Match the actual CellRescSrc before any resolution conversion.
    constexpr uint32_t sw=960,sh=540;
    const char* choice=std::getenv("TP_RENDER_SCALE");
    int scale=choice ? std::atoi(choice) : 1;
    if(scale!=2 && scale!=4) scale=1;
    unsigned outW=sw*scale,outH=sh*scale;
    tp_output_extent(&outW,&outH);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Start small enough to stay on the current display, then size the client
    // to the output or the largest proportional rectangle in the work area.
    if(!rsx_live_draw_enabled() || rsx_null_backend_init(sw,sh,title)!=0 ||
       rsx_live_draw_init(rsx_null_backend_get_hwnd(),sw,sh,tp_render::address,nullptr)!=0) {
        std::fprintf(stderr,"[probe] live engine initialization failed\n");
        std::exit(4);
    }
    rsx_null_backend_suppress_present(1);
    tp_render::live=true;
    tp_render::profile=std::getenv("TP_GRID_PROFILE")!=nullptr;
    tp_render::timeline=std::getenv("TP_TIMELINE")!=nullptr;
    HWND window=static_cast<HWND>(rsx_null_backend_get_hwnd());
    if(std::getenv("TP_INTERACTIVE")){
        MONITORINFO info{sizeof(MONITORINFO)};
        if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info)){
            RECT r=info.rcWork;
            RECT frame{};
            AdjustWindowRectExForDpi(&frame,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForWindow(window));
            double kx=double(r.right-r.left-(frame.right-frame.left))/outW;
            double ky=double(r.bottom-r.top-(frame.bottom-frame.top))/outH;
            double k=kx<ky?kx:ky;
            if(k>1.0 || k<=0.0)k=1.0;
            frame.right+=LONG(outW*k+.5);frame.bottom+=LONG(outH*k+.5);
            int ww=frame.right-frame.left, wh=frame.bottom-frame.top;
            SetWindowPos(window,nullptr,(r.left+r.right-ww)/2,(r.top+r.bottom-wh)/2,
                         ww,wh,SWP_NOZORDER|SWP_NOACTIVATE);
        }
    }
    if(std::getenv("TP_FULLSCREEN"))tp_fullscreen(window);
    std::fprintf(stderr,"[probe] live engine ready at %ux%u (scene %ux%u)\n",outW,outH,sw*scale,sh*scale);
    return 0;
}
extern "C" void tp_backend_present(){
    using namespace tp_render;
    static const bool log_frames=std::getenv("TP_GRID_BENCH") || profile;
    static unsigned last_flip;
    unsigned request=log_frames?cellGcm_flip_request_count():0;
    LONGLONG before=profile?ticks():0;
    static const bool trace_display=std::getenv("TP_STALLS")!=nullptr;
    LONGLONG display_start=trace_display?tp_stamp():0;
    if(tp_render::live)rsx_live_draw_present(cellGcmGetCurrentDisplayBufferId());
    else rsx_d3d12_backend_present();
    if(display_start)tp_record(display_start,25,0,0,request);
    if(request!=last_flip) {
        if((request>=1400 || (timeline && request>=tp_detail_first)) && request<=12000) {
            LARGE_INTEGER freq;
            QueryPerformanceFrequency(&freq);
            std::fprintf(stderr,"[tp-guest] %u %lld %lld\n",request,ticks(),freq.QuadPart);
            tp_log_clocks(request);
        }
        last_flip=request;
    }
    if(!profile)return;
    LONGLONG now=ticks();
    if(timeline){
        unsigned flip=cellGcm_flip_request_count();
        tp_window(flip);
        if(first && (flip>=1400 || flip>=tp_detail_first) && flip<=12001)
            std::fprintf(stderr,"[tp-host] %u %lld %lld %lld %lld %lld\n",flip,first,before,now,waits,drains);
        first=now;waits=drains=0;
        span("backend",before,now);
    }
    display+=now-before;
    ++presents;
    record_present(now);
    if(presents%120==0) {
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        double ms=1e3/(hz.QuadPart*120.0);
        std::fprintf(stderr,"[host-time] presents=%u polls=%u idle=%.2f drain=%.2f present=%.2f ms/frame\n",
            presents,polls,idle*ms,drain*ms,display*ms);
        idle=drain=display=0;
        polls=0;
    }
}
extern "C" int tp_backend_pump(){
    return tp_render::live?rsx_null_backend_pump_messages():rsx_d3d12_backend_pump_messages();
}
