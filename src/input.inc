#include <algorithm>
#include "buttons.h"
#include "live_settings.h"
extern "C" unsigned tp_host_slot(unsigned port){return tp_controls::profile().physical(port);}
extern "C" int tp_stick_zone(){return tp_controls::profile().zone();}
extern "C" void tp_host_buttons(XINPUT_STATE* s,unsigned port){
    tp_controls::profile().translate(s->Gamepad,port);
}
extern "C" unsigned tp_prompt_key(unsigned action,unsigned region){
    return tp_controls::profile().prompt(action,region);
}
extern "C" void tp_motor_level(XINPUT_VIBRATION* v){
    const int scale=tp_controls::profile().strength;
    v->wLeftMotorSpeed=WORD(v->wLeftMotorSpeed*scale/100);
    v->wRightMotorSpeed=WORD(v->wRightMotorSpeed*scale/100);
}
extern "C" int tp_live_assist(int boss,int boot){
    if(!tp_live::interactive())return boot;
    auto &s=tp_live::state();
    if(!s.ready)return boot;
    switch(boss){
        case 0:return s.drops;
        case 1:return s.boss;
        case 2:return s.smash;
        case 3:return s.burn;
        case 4:return s.rot;
        case 5:return s.protect;
        case 6:return s.reach;
        default:return 0;
    }
}
extern "C" int tp_live_shadows(){return tp_live::state().shadows.load();}
extern "C" int tp_motor_enabled(){
    auto &s=tp_live::state();
    // Keep the test runner's capability marker tied to this actual guard.
    static const bool allowed=[](){
        bool ok=tp_live::interactive();
        std::fprintf(stderr,"[input] hardware vibration %s\n",ok?"controlled by Settings":"blocked for automated input");
        return ok;
    }();
    return allowed && s.motors && !s.open;
}
#include "refresh_hold.h"
extern "C" int32_t cellPadGetData(uint32_t,void*);
extern "C" unsigned cellGcm_flip_request_count();
extern "C" bool tp_sdl_start();
extern "C" bool tp_sdl_update(bool,ULONGLONG);
extern "C" DWORD WINAPI tp_sdl_read(DWORD,XINPUT_STATE*);
void tp_fullscreen(HWND);

extern "C" void tp_work_arm(unsigned,unsigned);
namespace tp_pad {
using GetState=DWORD (WINAPI*)(DWORD,XINPUT_STATE*);
static GetState read_pad;
static bool sdl=false;
static HANDLE stop_event=nullptr, worker=nullptr;
static SRWLOCK lock=SRWLOCK_INIT;
static Buttons kb, pad;
static bool focused=false, connected=false, armed=false;
static ULONGLONG next=0, retry=0;
static bool active() {
    DWORD pid=0;
    HWND w=GetForegroundWindow();
    if (!w || IsIconic(w)) return false;
    GetWindowThreadProcessId(w,&pid);
    return pid==GetCurrentProcessId();
}
// Refresh digital edges and the left stick from one controller snapshot.
// The host loop may coalesce opportunistic polls, but a fresh libpad
// packet must never inherit that throttle. GetTickCount64 can remain
// unchanged across several SDL updates.
static short latest_lx=0;
static void sample(ULONGLONG ms,bool fresh=false) {
    if (!fresh && ms<next) return;
    next=ms+2;
    latest_lx=0;
    focused=active();
    static tp_controls::SoloSelect selectKey[2];
    static unsigned previousInput[2]{};
    if (!focused) { kb={}; pad={}; armed=false;selectKey[0]={};selectKey[1]={};return; }
    XINPUT_STATE state{};
    auto &profile=tp_controls::profile();
    DWORD slot=profile.slot;
    // A previously selected device may no longer be attached. Give a
    // lone pad to player one on startup without stealing it mid-session.
    static bool resolved=false;
    static ULONGLONG discovery=0;
    if(!resolved && read_pad && ms>=discovery){
        XINPUT_STATE temp{};
        unsigned found=0;
        for(DWORD j=0;j<4;j++)if(read_pad(j,&temp)==ERROR_SUCCESS)found|=1u<<j;
        if(!found)profile.noteInput(tp_controls::Keys);
        else {
            if(!(found&(1u<<slot)) && !(found&(found-1))){
                for(DWORD j=0;j<4;j++)if(found&(1u<<j)){profile.assign(0,int(j));slot=j;break;}
                retry=0;
            }
            resolved=true;
        }
        discovery=ms+750;
    }
    static DWORD previous=0;
    if(previous!=slot){
        previous=slot;pad={};connected=false;armed=false;retry=0;selectKey[0]={};selectKey[1]={};
    }
    if (ms>=retry) {
        bool ok=read_pad && read_pad(slot,&state)==ERROR_SUCCESS;
        if (ok!=connected) {
            std::fprintf(stderr,"[input] pad %lu %s\n",slot+1,ok?"connected":"disconnected");
            pad={};
        }
        if(!ok && connected)profile.disconnected(0,false);
        connected=ok;
        retry=ms+(ok || sdl ? 0:500);
    }
    auto& ui=tp_live::state();
    static DWORD secondSlot=4;
    static ULONGLONG retry2=0;
    const DWORD two=profile.physical(1);
    if(two!=secondSlot){secondSlot=two;retry2=0;selectKey[1]={};}
    XINPUT_STATE second{};
    bool haveTwo=read_pad && ms>=retry2 && read_pad(two,&second)==ERROR_SUCCESS;
    if(!haveTwo && ms>=retry2){
        profile.disconnected(1,connected);
        retry2=ms+500;
    }
    auto observe=[&](unsigned port,const XINPUT_STATE& packet,bool live){
        if(!live){previousInput[port]=0;selectKey[port]={};return;}
        unsigned mask=tp_controls::activity(packet.Gamepad,(std::max)(profile.zone(),9000));
        if((armed || ui.open) && (mask&~previousInput[port])){
            profile.noteInput(int(port));
            // Pad-only play can outlast the Windows display idle timer.
            // Count real, focused button/stick edges like keyboard activity.
            // No continuous power request, and no idle or replay keepalive.
            static ULONGLONG nextDisplayActivity=0;
            if(ms>=nextDisplayActivity && tp_live::interactive()){
                SetThreadExecutionState(ES_DISPLAY_REQUIRED);
                nextDisplayActivity=ms+15000;
            }
        }
        previousInput[port]=mask;
        // The title registers SELECT as a chord modifier. Pass it through
        // and use only an unmodified release, never a reassigned button.
        if(!ui.ready || ui.capture || (!armed && !ui.open) ||
           tp_controls::at(port?profile.bindings2:profile.bindings,15)!=15)selectKey[port]={};
        else if(selectKey[port].sample(mask) && ui.window)PostMessageW(ui.window,tp_live::menuSelect,0,port);
    };
    observe(0,state,connected);observe(1,second,haveTwo);
    if(ui.open){
        static ULONGLONG refreshPads=0;
        if(ms>=refreshPads){
            unsigned mask=0;XINPUT_STATE temp{};
            if(read_pad)for(DWORD j=0;j<4;j++)if(read_pad(j,&temp)==ERROR_SUCCESS)mask|=1u<<j;
            if(ui.connectedSlots.exchange(mask)!=mask)++ui.revision;
            refreshPads=ms+500;
        }
        bool paired=ui.player?haveTwo:connected;
        if(ui.connected.exchange(paired)!=paired)++ui.revision;
        bool bind=ui.capture && ui.page==tp_live::Buttons;
        tp_live::pad(connected && (!bind || !ui.player)?tp_controls::buttons(state.Gamepad):0,0);
        tp_live::pad(haveTwo && (!bind || ui.player)?tp_controls::buttons(second.Gamepad):0,1);
        kb={};pad={};armed=false;return;
    }
    tp_live::pad(0,0);tp_live::pad(0,1);
    if(connected)tp_host_buttons(&state,0);
    uint16_t k=0;
    for(unsigned i=0;i<16;i++) if(GetAsyncKeyState(profile.keyboard[i]) & 0x8000) k |= 1u<<i;
    auto b=connected ? xbuttons(state.Gamepad) : 0;
    if(connected)latest_lx=state.Gamepad.sThumbLX;
    if (!armed) { armed=!k && !b && !(GetAsyncKeyState(VK_RETURN)&0x8000) &&
        !(GetAsyncKeyState(VK_ESCAPE)&0x8000) && !(GetAsyncKeyState(VK_SPACE)&0x8000); return; }
    if(k&~kb.held)profile.noteInput(tp_controls::Keys);
    kb.sample(k,ms);
    pad.sample(b,ms);
}
// A key can go down and back up between two polls. Read press edges
// from our own D3D12 window's message stream, ignoring auto-repeat.
static WNDPROC original=nullptr;
static LRESULT CALLBACK game_messages(HWND w,UINT msg,WPARAM key,LPARAM lp) {
    tp_refresh::changed(w,msg);
    const bool wasOpen=tp_live::state().open;
    if(tp_live::message(w,msg,key,lp)){
        if(wasOpen!=tp_live::state().open){
            AcquireSRWLockExclusive(&lock);
            kb={};pad={};armed=false;latest_lx=0;
            ReleaseSRWLockExclusive(&lock);
        }
        return msg==WM_SETCURSOR?TRUE:0;
    }
    if (msg==WM_KEYDOWN && !(lp & (1LL<<30)) && active()) {
        if(key==VK_F8 && std::getenv("TP_WORK_DIR")){
            tp_work_arm(cellGcm_flip_request_count(),0);
            return 0;
        }
        if(key==VK_F11){tp_fullscreen(w);tp_live::saveEdit(tp_live::Fullscreen);return 0;}
        for(unsigned i=0;i<16;i++) if (key==WPARAM(tp_controls::profile().keyboard[i].load())) {
            AcquireSRWLockExclusive(&lock);
            if (armed && !(kb.held & (1u<<i))) {
                tp_controls::profile().noteInput(tp_controls::Keys);
                kb.pending|=1u<<i;
                kb.press[i]=GetTickCount64();
            }
            ReleaseSRWLockExclusive(&lock);
            break;
        }
    }
    if(msg==WM_CLOSE && tp_live::state().saveError)tp_live::saveEdit(-1);
    if (msg==WM_KILLFOCUS) {
        AcquireSRWLockExclusive(&lock);
        kb={}; pad={}; armed=false; focused=false;
        ReleaseSRWLockExclusive(&lock);
    }
    return CallWindowProcA(original,w,msg,key,lp);
}
static BOOL CALLBACK find_game(HWND w,LPARAM) {
    char name[64]={};
    GetClassNameA(w,name,sizeof(name));
    if (std::strcmp(name,"ps3recomp_d3d12") && std::strcmp(name,"ps3recomp_null")) return TRUE;
    original=(WNDPROC)SetWindowLongPtrA(w,GWLP_WNDPROC,(LONG_PTR)game_messages);
    if(original) std::fprintf(stderr,"[input] listening to game window button edges\n");
    return FALSE;
}
// Offline only. Preserve release times and simultaneous buttons. Older
// interactive logs contain digital transitions, not the analogue axes.
struct ReplayKey {unsigned at,mask;};
static ReplayKey replay[8192];
static unsigned count=0,cursor=0;
static uint16_t replay_keys(){
    unsigned at=cellGcm_flip_request_count();
    const unsigned start=cursor;
    while(cursor<count && replay[cursor].at<=at){
        // Each poll may consume one same-request event (press then release).
        if(replay[cursor].at==at && cursor && replay[cursor-1].at==at && cursor>start)break;
        if((cursor%100)==0)std::fprintf(stderr,"[tp-pad] %u at=%u scheduled=%u\n",cursor,at,replay[cursor].at);
        ++cursor;
    }
    return cursor?uint16_t(replay[cursor-1].mask):0;
}
// Match the existing port's XInput deadzone, scaling and truncation.
// Only refresh the horizontal axis, on the game's own fresh packet.
static uint16_t left_axis(short raw){
    const int zone=tp_stick_zone();
    int value=raw>zone ? raw-zone : raw<-zone ? raw+zone : 0;
    return uint16_t(128+int(float(value)/float(32767-zone)*127.f));
}
static void data(ppu_context* c) {
    const uint32_t port=c->gpr[3], ea=c->gpr[4];
    int32_t rc=cellPadGetData(port,(void*)uintptr_t(ea));
    c->gpr[3]=uint32_t(rc);
    if (rc || port>1 || !ea || vm_read32(ea)<8) return;

    AcquireSRWLockExclusive(&lock);
    auto now=GetTickCount64();
    if(!count)sample(now,true);
    const bool enabled=!count && focused && armed && active() && !tp_live::state().open;
    const uint16_t key=port ? 0 : kb.consume(now);
    const uint16_t ctrl=port ? 0 : pad.consume(now);
    const uint16_t horizontal=(kb.held | pad.held)&0xa0;
    const bool update_lx=enabled && !port && connected;
    const short lx=latest_lx;
    ReleaseSRWLockExclusive(&lock);
    if (port && (enabled || count)) return;
    // Preserve the libpad packet header, other axes, triggers and sensors.
    // On focus loss release both players. Keyboard can coexist with slot 0.
    uint32_t a=ea+4;
    uint16_t mask=count ? replay_keys() : enabled ? uint16_t(ctrl|key) : 0;
    // A released edge followed by the opposite direction between two
    // packets should not cancel the held direction for an entire tick.
    if(enabled && !port && (mask&0xa0)==0xa0 && (horizontal==0x20 || horizontal==0x80))
        mask=uint16_t((mask&~0xa0u)|horizontal);
    if(update_lx)vm_write16(a+12,left_axis(lx));
    vm_write16(a+4,mask&255);
    vm_write16(a+6,mask>>8);
    if (!enabled) for(unsigned i=4;i<=7;i++) vm_write16(a+2*i,128);
    if (enabled && (key&0xf0)) {
        if (key&mask&0xa0) vm_write16(a+12,(key&mask&0x80)?0:255);
        if (key&0x50) vm_write16(a+14,(key&0x10)?0:255);
    }
    if (vm_read32(ea)>=20) {
        for (unsigned i=0;i<12;i++) {
            const unsigned bit=1u<<pressure[i], addr=a+16+2*i;
            if (!(mask&bit)) vm_write16(addr,0);
            else if (count || (key&bit) || !vm_read16(addr)) vm_write16(addr,255);
        }
    }
    static unsigned last=0;
    if (!port && mask!=last) {
        std::fprintf(stderr,"[input] flip=%u buttons=%04X\n",cellGcm_flip_request_count(),mask);
        last=mask;
    }
}
static bool running=false;
static DWORD WINAPI poll_sdl(void*) {
    // Do not make a short pad sample depend on the default Windows
    // timer quantum. This timer belongs only to the input worker.
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    HANDLE events[2]={stop_event,timer};
    for(;;){
        const bool foreground=active();
        bool reset=tp_sdl_update(foreground,GetTickCount64());
        AcquireSRWLockExclusive(&lock);
        if(reset){pad={};armed=false;}
        sample(GetTickCount64(),true);
        const bool fast=foreground && connected;
        ReleaseSRWLockExclusive(&lock);
        LARGE_INTEGER delay{};
        delay.QuadPart=-20000; // 2 ms in 100 ns units
        if(fast && timer && SetWaitableTimer(timer,&delay,0,nullptr,nullptr,FALSE)){
            if(WaitForMultipleObjects(2,events,FALSE,INFINITE)!=WAIT_OBJECT_0+1)break;
        }else if(WaitForSingleObject(stop_event,fast?2:4)!=WAIT_TIMEOUT)break;
    }
    if(timer)CloseHandle(timer);
    tp_sdl_update(false,GetTickCount64());
    return 0;
}
}
void tp_input_stop(){
    if(tp_pad::worker){
        SetEvent(tp_pad::stop_event);
        WaitForSingleObject(tp_pad::worker,1000);
    }
}
void tp_input_start() {
    if(std::getenv("TP_GRID_BENCH") && std::getenv("TP_REPLAY_PAD")){
        FILE *fp=std::fopen("replay.txt","r");
        if(!fp)std::exit(2);
        while(tp_pad::count<8192){
            auto &e=tp_pad::replay[tp_pad::count];
            int rc=std::fscanf(fp,"%u %x",&e.at,&e.mask);
            if(rc==EOF)break;
            if(rc!=2 || e.mask>65535 || (tp_pad::count && e.at<tp_pad::replay[tp_pad::count-1].at))std::exit(2);
            ++tp_pad::count;
        }
        std::fclose(fp);
        if(!tp_pad::count || tp_pad::count>=8192)std::exit(2);
        ps3_hle_register_ctx(0x8b72cda1,"cellPadGetData",tp_pad::data);
        std::fprintf(stderr,"[tp-pad] offline transitions=%u\n",tp_pad::count);
        return;
    }
    tp_pad::sdl=tp_sdl_start();
    if(tp_pad::sdl){
        tp_pad::read_pad=tp_sdl_read;
        tp_pad::stop_event=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(tp_pad::stop_event)
            tp_pad::worker=CreateThread(nullptr,0,tp_pad::poll_sdl,nullptr,0,nullptr);
        if(!tp_pad::worker) std::fprintf(stderr,"[input] SDL3 using frame polling\n");
    } else {
        HMODULE dll=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (dll) tp_pad::read_pad=(tp_pad::GetState)GetProcAddress(dll,"XInputGetState");
    }
    ps3_hle_register_ctx(0x8b72cda1,"cellPadGetData",tp_pad::data);
    tp_pad::running=true;
    std::fprintf(stderr,"[input] focused keyboard and %s sampling active\n",tp_pad::sdl?"SDL3":"XInput");
}
void tp_input_poll() {
    if (!tp_pad::running) return;
    if(tp_pad::sdl && !tp_pad::worker)tp_sdl_update(tp_pad::active(),GetTickCount64());
    if (!tp_pad::original) EnumThreadWindows(GetCurrentThreadId(),tp_pad::find_game,0);
    AcquireSRWLockExclusive(&tp_pad::lock);
    tp_pad::sample(GetTickCount64());
    ReleaseSRWLockExclusive(&tp_pad::lock);
}


