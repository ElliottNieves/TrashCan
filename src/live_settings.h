#pragma once
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <cstdio>
#include "frame_rate.h"
#include "live_controls.h"
#include <cstdlib>
#include <cstring>
#include <windows.h>
#include <Xinput.h>
void tp_fullscreen(HWND);
extern "C" void tp_motors_off();
extern "C" void tp_audio_set_volumes(int master,int music,int effects);
namespace tp_live {
enum Page { Display, Sound, Controls, Cheats, Buttons, Keyboard };
constexpr int tabCount=Cheats+1,tabWidth=648/tabCount;
enum Row { Counter, Rate, Sync, Fullscreen, AA, Shadows, Lens,
    MasterVolume, MusicVolume, EffectsVolume,
    Shortcut, QuitShortcut, Player, Device, Layout, SwapFaces, Deadzone, Rumble, Strength, PadMap, KeyMap,
    Drops, Boss, Smash, Burn, Rot, Protect, Reach, Reset, ExitGame, ReportIssue, Bind };
inline bool option(const char *key){auto s=std::getenv(key);return s && std::strcmp(s,"1")==0;}
inline bool interactive(){
    static const bool enabled=option("TP_INTERACTIVE") && !std::getenv("TP_GRID_BENCH") &&
         !std::getenv("TP_REPLAY_PAD") && !std::getenv("PAD_SCRIPT") &&
         !std::getenv("PAD_FILE") && !std::getenv("PAD_AUTOPRESS");
    return enabled;
}
inline int msaa(){
    auto s=std::getenv("TP_AA");
    return !s?0:!_stricmp(s,"MSAA2x")?2:!_stricmp(s,"MSAA4x")?4:0;
}
struct State {
    std::atomic<bool> ready{false},open{false},vrrSupport{false},fullscreen{false};
    std::atomic<bool> saveError{false},confirmQuit{false};
    std::atomic<int> master{tp_controls::envInt("TP_MASTER_VOLUME",0,100,100)};
    std::atomic<int> music{tp_controls::envInt("TP_MUSIC_VOLUME",0,100,100)};
    std::atomic<int> effects{tp_controls::envInt("TP_EFFECTS_VOLUME",0,100,100)};
    std::atomic<bool> capture{false},invalid{false},connected{false};
    std::atomic<int> page{Display},row{0},player{0},owner{0},counter{tp_controls::envInt("TP_FPS_COUNTER",0,2,0)},rate{60},maxRate{60},height{0};
    std::atomic<unsigned> connectedSlots{0};
    std::atomic<int> outputWidth{0},outputHeight{0};
    // Last successful presentation before opening Settings. Keep the
    // half-second counter sample even while the user writes a report.
    std::atomic<unsigned> reportStage{0},reportFlip{0},reportFps{0},reportSource{0},reportPeak{0};
    std::atomic<int> rateEntry{-1}; // -1 when no keyboard edit is pending
    std::atomic<bool> vrr{option("TP_VRR")};
    std::atomic<int> aa{msaa()};
    std::atomic<bool> msaaFailed{false};
    std::atomic<int> lens{tp_controls::envInt("TP_LENS_FOCUS",0,2,0)==2?2:0};
    const bool smoothFocus=option("TP_SMOOTH_FOCUS");
    std::atomic<bool> shadows{option("TP_HIGH_SHADOWS")},motors{option("TP_RUMBLE")};
    std::atomic<bool> drops{option("TP_PLAY_DROPS")},boss{option("TP_PLAY_BOSS")};
    std::atomic<bool> smash{option("TP_PLAY_SMASH")},burn{option("TP_PLAY_BURN")};
    std::atomic<bool> rot{option("TP_PLAY_ROT")},protect{option("TP_PLAY_PROTECT")};
    std::atomic<bool> reach{option("TP_PLAY_REACH")};
    std::atomic<unsigned> revision{1},volumeRows{0};
    std::atomic<HWND> window{nullptr};
    std::atomic<int> left{0},top{0},width{0},tall{0};
    const int multisample=msaa(), launchRate=tp_rates::requested();
    State(){
        auto a=std::getenv("TP_AA");if(a && !_stricmp(a,"FXAA"))aa=1;
        if(a && !_stricmp(a,"SMAA"))aa=3;
    }
};
inline State &state(){static State data;return data;}
#include "report_window.inc"
constexpr UINT menuKey=WM_APP+0x348,menuSelect=WM_APP+0x349;
constexpr int panelW=704,panelH=1272;
inline bool binding(int page){return page==Buttons || page==Keyboard;}
inline int rows(int page){
    return binding(page)?16:page==Display?MasterVolume-Counter:page==Sound?Shortcut-MasterVolume:
        page==Controls?Drops-Shortcut:Reset-Drops;
}
inline int resetRow(int page){return rows(page)+int(!binding(page));}
inline int lastRow(int page){return resetRow(page)+int(!binding(page));}
inline int visible(int page){return binding(page)?8:resetRow(page);}
inline int panelHeight(int page){return panelH-(12-visible(page))*62;}
inline int group(int page){return binding(page)?Controls:page;}
inline int rowTop(int i){return 220+i*62;}
inline int action(int page,int i){
    if(i>=resetRow(page))return i==resetRow(page)||binding(page)?Reset:ExitGame;
    if(i==rows(page))return ReportIssue;
    if(binding(page))return Bind+i;
    return (page==Controls?Shortcut:page==Cheats?Drops:page==Sound?MasterVolume:Counter)+i;
}
#include "live_save.inc"
inline bool usable(int row){
    auto& s=state();
    if(row==Rate)return s.maxRate>30;
    if(row==Sync)return s.vrrSupport && s.rate!=0;
    if(row==Lens)return s.smoothFocus;
    if(row==Shadows)return s.height>=1080;
    return true;
}
inline void selectPage(int page,int i=0){
    auto &s=state();
    s.confirmQuit=false;
    s.row=i;s.page=page;s.capture=false;s.invalid=false;s.rateEntry=-1;++s.revision;
}
// Moving the highlight alone changes two rows and the hint. Closing an
// in-progress rate edit also changes its value, so redraw the whole page.
inline void selectRow(int row){
    auto &s=state();
    s.row=row;
    const bool disarmed=s.confirmQuit.exchange(false);
    if(s.rateEntry.exchange(-1)>=0 || disarmed)++s.revision;
}
inline void updateVolume(){
    auto &s=state();
    tp_audio_set_volumes(s.master,s.music,s.effects);
}
inline void resetSection(HWND w,int page){
    auto &s=state();auto &p=tp_controls::profile();
    const int oldKey=p.hotkey,oldQuit=p.quitKey;
    if(page==Display){
        s.counter=0;s.rate=s.maxRate>=60?60:s.maxRate.load();
        s.vrr=false;s.aa=0;s.shadows=true;s.lens=0;
        if(!s.fullscreen)tp_fullscreen(w);
    }else if(page==Sound){
        s.master=100;s.music=100;s.effects=100;updateVolume();
    }else if(page==Controls){
        if(s.motors)tp_motors_off();
        s.motors=false;s.player=0;p.reset();
    }else if(page==Buttons)(s.player?p.bindings2:p.bindings)=tp_controls::identity();
    else if(page==Keyboard){
        p.resetKeys();
        if(p.used(p.hotkey))p.hotkey=VK_F1;
        if(p.used(p.quitKey)||p.quitKey==p.hotkey)p.quitKey=0;
    }else{s.drops=false;s.boss=false;s.smash=false;s.burn=false;s.rot=false;s.protect=false;s.reach=false;}
    saveEdit(Reset,page,p.hotkey!=oldKey,p.quitKey!=oldQuit);
    s.rateEntry=-1;s.capture=false;s.invalid=false;++s.revision;
}
inline void change(HWND window,int dir,bool activate,bool repeat=false){
    auto& s=state();auto &p=tp_controls::profile();
    int page=s.page,i=s.row,row=action(page,i);
    if(!usable(row))return;
    s.rateEntry=-1;s.invalid=false;
    if(binding(page)&&row!=Reset){
        if(activate)s.capture=page!=Buttons || s.connected;
        else s.row=i^8;
    }else switch(row){
        case Counter:s.counter=(s.counter+dir+3)%3;break;
        case Rate:s.rate=tp_rates::advance(s.rate,dir,s.launchRate,s.maxRate);break;
        case Sync:s.vrr=!s.vrr;break;
        case Fullscreen:tp_fullscreen(window);break;
        case AA:{
            int v=s.aa,m=s.msaaFailed?0:s.multisample;
            // Keep the allocated MSAA count available for switching back.
            s.aa=dir>0?(v==0?1:v==1?3:v==3?m:0):(v==0?(m?m:3):v==1?0:v==3?1:3);
            if(m && s.msaaFailed)s.aa.compare_exchange_strong(m,0);
            break;
        }
        case Lens:s.lens=s.lens==2?0:2;break;
        case Shadows:s.shadows=!s.shadows;break;
        case Player:s.player=1-s.player;s.connected=(s.connectedSlots&(1u<<p.physical(s.player)))!=0;break;
        case Device:{
            const int slot=p.physical(s.player);
            const unsigned mask=s.connectedSlots;
            for(int j=1;j<=4;j++){
                int next=(slot+dir*j+4)%4;
                if(!(mask&(1u<<next)))continue;
                if(next==slot)return;
                if(s.motors)tp_motors_off();
                p.assign(s.player,next);break;
            }
            break;
        }
        case Layout:{auto &style=s.player?p.style2:p.style;style=(style+dir+3)%3;break;}
        case SwapFaces:{auto &swap=s.player?p.swap2:p.swap;swap=!swap;break;}
        case Deadzone:p.dead=(p.dead+dir*2+52)%52;break;
        case Strength:p.strength=((p.strength/10+dir+9)%10+1)*10;break;
        case Rumble:s.motors=!s.motors;if(!s.motors)tp_motors_off();break;
        case MasterVolume:case MusicVolume:case EffectsVolume:{
            auto &level=row==MasterVolume?s.master:row==MusicVolume?s.music:s.effects;
            int next=std::clamp(level.load()+dir*5,0,100);
            if(level==next)return;
            level=next;updateVolume();break;
        }
        case Shortcut:case QuitShortcut:if(activate)s.capture=true;break;
        case PadMap:if(activate)selectPage(Buttons);break;
        case KeyMap:if(activate)selectPage(Keyboard);break;
        case Drops:s.drops=!s.drops;break;
        case Boss:s.boss=!s.boss;break;
        case Smash:s.smash=!s.smash;break;
        case Burn:s.burn=!s.burn;break;
        case Rot:s.rot=!s.rot;break;
        case Protect:s.protect=!s.protect;break;
        case Reach:s.reach=!s.reach;break;
        case Reset:if(activate)resetSection(window,page);return;
        case ReportIssue:
            if(activate && interactive() && !openReport())
                MessageBoxW(window,L"Could not open the report window. Check that TrashCanLauncher.exe is in the game folder.",
                            L"TrashCan",MB_OK|MB_ICONWARNING);
            return;
        case ExitGame:
            if(activate){
                if(s.confirmQuit.exchange(true)){
                    // Take the same close path as the window's close button.
                    s.confirmQuit=false;PostMessageW(window,WM_CLOSE,0,0);
                }
                ++s.revision;
            }
            return;
    }
    if(!binding(page) && row!=Player && row!=Shortcut && row!=QuitShortcut && row!=PadMap && row!=KeyMap)
        saveEdit(row,-1,false,false,repeat && page==Sound);
    if(page==Sound && i<rows(Sound))s.volumeRows.fetch_or(1u<<i);
    else ++s.revision;
}
inline void toggle(){
    auto& s=state();s.open=!s.open;s.capture=false;s.rateEntry=-1;s.invalid=false;
    s.confirmQuit=false;
    if(s.saveError || settingsTimer().window)saveEdit(-1);
    if(s.open && s.motors)tp_motors_off();
    ++s.revision;
}
inline bool message(HWND w,UINT msg,WPARAM key,LPARAM lp){
    auto &s=state();if(!s.ready)return false;
    if(msg==WM_TIMER && key==saveTimer){
        if(settingsTimer().window)saveEdit(-1);
        return true;
    }
    if(msg==WM_CLOSE && (s.saveError || settingsTimer().window))
        saveEdit(-1,-1,false,false,false,true);
    if((msg==WM_KILLFOCUS || msg==WM_KEYUP) && settingsTimer().window)saveEdit(-1);
    auto &p=tp_controls::profile();
    bool keyboard=msg==WM_KEYDOWN || (msg==WM_SYSKEYDOWN && key==VK_F10 && !(lp&(1LL<<29)));
    bool button=msg==menuKey;
    int page=s.page,i=s.row,n=rows(page);
    bool repeat=keyboard && (lp&(1LL<<30));
    // Only claim the Windows close shortcut while recording its replacement.
    if(msg==WM_SYSKEYDOWN && key==VK_F4 && (lp&(1LL<<29)) && s.open && action(page,i)==QuitShortcut){
        if(lp&(1LL<<30))return true;
        if(s.capture){
            p.quitKey=0;s.capture=false;s.invalid=false;saveEdit(QuitShortcut);++s.revision;return true;
        }
    }
    if(msg==WM_KILLFOCUS && s.capture){s.capture=false;s.invalid=false;++s.revision;}
    if(msg==WM_KILLFOCUS && s.confirmQuit.exchange(false))++s.revision;
    if(msg==menuSelect){
        if(!s.capture){s.owner=int(lp);if(!s.open)s.player=int(lp);toggle();}
        return true;
    }
    if(keyboard && !s.capture && key==WPARAM(p.hotkey.load())){
        if(!repeat){s.owner=0;toggle();}
        return true;
    }
    if(keyboard && !s.capture && key && key==WPARAM(p.quitKey.load())){
        if(!repeat){
            s.owner=0;
            if(!s.open)toggle();
            const int target=group(page);
            selectPage(target,lastRow(target));
            s.confirmQuit=true;
        }
        return true;
    }
    if(!s.open)return false;
    if(msg==WM_SETCURSOR && LOWORD(lp)==HTCLIENT){
        SetCursor(LoadCursor(nullptr,IDC_ARROW));return true;
    }
    if(msg==WM_LBUTTONDOWN || msg==WM_MOUSEMOVE){
        const int wpx=s.width,hpx=s.tall;
        if(!wpx || !hpx)return true;
        int x=(int(short(LOWORD(lp)))-s.left)*panelW/wpx;
        int y=(int(short(HIWORD(lp)))-s.top)*panelHeight(page)/hpx;
        bool click=msg==WM_LBUTTONDOWN;
        if(click && x>=610 && x<=680 && y>=12 && y<76){toggle();return true;}
        if(click && x>=28 && x<676 && y>=145 && y<202){selectPage((x-28)/tabWidth);return true;}
        if(s.capture){
            if(click){s.capture=false;s.invalid=false;++s.revision;}
            return true;
        }
        if(binding(page) && click && y>=12 && y<76 && x>=20 && x<170){selectPage(Controls);return true;}
        int local=(y-220)/62;
        if(x>=26 && x<=panelW-26 && y>=220 && local<=visible(page) && (y-220)%62<59){
            int pick=local==visible(page)?resetRow(page)+int(!binding(page)&&x>=352):local+(binding(page)&&x>=352?8:0);
            if(i!=pick)selectRow(pick);
            if(click)change(w,x>=399 && x<489?-1:1,true);
        }
        return true;
    }
    if(!keyboard && !button)return false;
    bool volumeStep=page==Sound && i<n && (key==VK_LEFT || key==VK_RIGHT);
    if(repeat && (s.capture || (key!=VK_UP && key!=VK_DOWN && !volumeStep)))return true;
    if(button){
        if(s.capture && page==Buttons && int(lp)!=s.player)return true;
        if(s.owner.exchange(int(lp))!=int(lp))++s.revision;
        key=tp_controls::canonical(lp?p.swap2:p.swap,WORD(key));
    }
    if(s.capture){
        if(keyboard && key==VK_ESCAPE)s.capture=false;
        else if(page==Buttons && button && s.connected){
            for(int a=0;a<16;a++)if(key&(1<<tp_controls::layout[a].bit)){
                auto &map=s.player?p.bindings2:p.bindings;
                map=tp_controls::exchange(map,i,a);saveEdit(PadMap);
                s.capture=false;break;
            }
        }else if(page!=Buttons && keyboard){
            if(page==Keyboard){s.capture=!p.bindKey(i,int(key));if(!s.capture)saveEdit(KeyMap);}
            else if(tp_controls::allowed(int(key),true) && !p.used(int(key))){
                if(action(page,i)==QuitShortcut){
                    if(key!=VK_F1 && key!=WPARAM(p.hotkey.load())){
                        p.quitKey=int(key);s.capture=false;saveEdit(QuitShortcut);
                    }
                }else if(key!=WPARAM(p.quitKey.load())){
                    p.hotkey=int(key);s.capture=false;saveEdit(Shortcut);
                }
            }
            s.invalid=s.capture.load();
        }else if(button && (key&XINPUT_GAMEPAD_B))s.capture=false;
        if(!s.capture)s.invalid=false;
        ++s.revision;return true;
    }
    if(button){
        key=(key&XINPUT_GAMEPAD_B)?VK_ESCAPE:(key&XINPUT_GAMEPAD_A)?VK_RETURN:
            (key&XINPUT_GAMEPAD_LEFT_SHOULDER)?VK_PRIOR:(key&XINPUT_GAMEPAD_RIGHT_SHOULDER)?VK_NEXT:
            (key&XINPUT_GAMEPAD_DPAD_UP)?VK_UP:(key&XINPUT_GAMEPAD_DPAD_DOWN)?VK_DOWN:
            (key&XINPUT_GAMEPAD_DPAD_LEFT)?VK_LEFT:(key&XINPUT_GAMEPAD_DPAD_RIGHT)?VK_RIGHT:0;
    }
    if(key==VK_F11)return false;
    if(key==VK_TAB || key==VK_PRIOR || key==VK_NEXT){
        bool prev=key==VK_PRIOR || (key==VK_TAB && (GetKeyState(VK_SHIFT)&0x8000));
        selectPage((group(page)+(prev?tabCount-1:1))%tabCount);return true;
    }
    if(page==Display && i==Rate && usable(Rate)){
        int entry=s.rateEntry;
        if(keyboard && ((key>='0' && key<='9') || (key>=VK_NUMPAD0 && key<=VK_NUMPAD9))){
            const int digit=int(key)-(key>=VK_NUMPAD0?VK_NUMPAD0:'0');
            if(entry<0)entry=0;
            if(entry<1000)s.rateEntry=entry*10+digit;
            ++s.revision;return true;
        }
        if(entry>=0){
            if(key==VK_BACK){s.rateEntry=entry>=10?entry/10:-1;++s.revision;return true;}
            if(key==VK_ESCAPE){s.rateEntry=-1;++s.revision;return true;}
            if(key==VK_RETURN){
                if(entry>=30 && entry<=s.maxRate){s.rate=entry;s.rateEntry=-1;saveEdit(Rate);}
                ++s.revision;return true;
            }
        }
        if(keyboard && key=='U'){s.rate=0;s.rateEntry=-1;saveEdit(Rate);++s.revision;return true;}
    }
    if(key==VK_ESCAPE){
        if(s.confirmQuit.exchange(false))++s.revision;
        else if(binding(page))selectPage(Controls,page==Buttons?PadMap-Shortcut:KeyMap-Shortcut);
        else toggle();
    }else if(key==VK_UP || key==VK_DOWN){
        const int count=lastRow(page)+1;
        selectRow((i+(key==VK_UP?-1:1)+count)%count);
    }else if(!binding(page) && i>=resetRow(page) && (key==VK_LEFT || key==VK_RIGHT)){
        selectRow(i==resetRow(page)?lastRow(page):resetRow(page));
    }else if(key==VK_RIGHT || key==VK_RETURN || key==VK_SPACE || key==VK_LEFT)
        change(w,key==VK_LEFT?-1:1,key==VK_RETURN || key==VK_SPACE,repeat);
    return true;
}
// Only rising physical edges navigate or bind. Never invoke window code
// under the input sampler lock, even for a full-screen transition.
inline void pad(WORD buttons,unsigned port=0){
    static WORD previous[2]{};
    static bool opened[2]{};
    auto &last=previous[port];auto &wasOpen=opened[port];
    auto& s=state();
    if(!s.open){wasOpen=false;last=buttons;return;}
    WORD pressed=wasOpen?WORD(buttons&~last):0;last=buttons;wasOpen=true;
    if(pressed && s.window)PostMessageW(s.window,menuKey,pressed,port);
}
}
