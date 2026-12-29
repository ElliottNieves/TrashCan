// SDL3 owns device discovery. The runtime keeps its PS3 packet layout,
// pressure/sensor modes, stick deadzones and actuator translation.
#include "buttons.h"
#include "live_controls.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
namespace {
struct Device {
    SDL_JoystickID id;
    SDL_Gamepad* handle;
    XINPUT_STATE state;
    WORD low, high;
    ULONGLONG renewed;
};
Device slots[4]{};
SRWLOCK mutex=SRWLOCK_INIT;
ULONGLONG next_scan;
bool ready;
constexpr SDL_GamepadButton byBit[]={
    SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_START,SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_LEFT_STICK,SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_INVALID,SDL_GAMEPAD_BUTTON_INVALID,
    SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST,SDL_GAMEPAD_BUTTON_NORTH
};
SHORT invert(Sint16 v) { return v==-32768 ? 32767 : SHORT(-v); }
BYTE trigger(Sint16 v) { return v<0 ? 0 : BYTE((int(v)*255+16383)/32767); }
void rescan(){
    int n=0;
    SDL_JoystickID* list=SDL_GetGamepads(&n);
    for(int i=0;i<n;i++){
        bool known=false;
        for(auto &d:slots)if(d.id==list[i])known=true;
        if(known)continue;
        for(int p=0;p<4;p++) if(!slots[p].handle){
            SDL_Gamepad* h=SDL_OpenGamepad(list[i]);
            if(h){
                slots[p].id=list[i];
                slots[p].handle=h;
                tp_controls::names().set(p,SDL_GetGamepadName(h));
                std::fprintf(stderr,"[input] SDL3 port %d connected: %s\n",p,SDL_GetGamepadName(h));
            }
            break;
        }
    }
    SDL_free(list);
}
}
extern "C" int tp_sdl_ready(){return ready;}
extern "C" bool tp_sdl_start(){
    if(std::getenv("TP_XINPUT_ONLY"))return false;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1"); // Win32, no SDL window. Filter focus ourselves.
    if(!SDL_InitSubSystem(SDL_INIT_GAMEPAD)){
        std::fprintf(stderr,"[input] SDL3 init failed: %s\n",SDL_GetError());
        return false;
    }
    SDL_SetGamepadEventsEnabled(false);
    SDL_SetJoystickEventsEnabled(false);
    if(const char* mappings=std::getenv("TP_PAD_MAPPINGS"))
        std::fprintf(stderr,"[input] external SDL mappings loaded: %d\n",SDL_AddGamepadMappingsFromFile(mappings));
    ready=true;
    std::fprintf(stderr,"[input] SDL3 gamepad backend %d ready, four controller slots\n",SDL_GetVersion());
    return true;
}
// Update and enumerate from one polling thread. Never hold the game's
// keyboard lock while SDL enumerates devices or talks to the HID driver.
extern "C" bool tp_sdl_update(bool focused, ULONGLONG ms){
    bool changed=false;
    SDL_UpdateGamepads();
    AcquireSRWLockExclusive(&mutex);
    for(auto& d:slots) if(d.handle && !SDL_GamepadConnected(d.handle)){
        std::fprintf(stderr,"[input] SDL3 port %d disconnected\n",int(&d-slots));
        tp_controls::names().set(unsigned(&d-slots),nullptr);
        SDL_CloseGamepad(d.handle);
        d={};
        next_scan=0;
        changed=true;
    }
    if(ms>=next_scan){rescan();next_scan=ms+500;}
    for(auto& d:slots) if(auto h=d.handle){
        XINPUT_GAMEPAD g{};
        for(unsigned i=0;i<16;++i)
            if(byBit[i]!=SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(h,byBit[i])) g.wButtons|=WORD(1u<<i);
        g.sThumbLX=SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFTX);
        g.sThumbLY=invert(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFTY));
        g.sThumbRX=SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHTX);
        g.sThumbRY=invert(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHTY));
        g.bLeftTrigger=trigger(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
        g.bRightTrigger=trigger(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
        if(!focused){d.low=0;d.high=0;}
        if(d.renewed && (!d.low && !d.high)){
            SDL_RumbleGamepad(h,0,0,0);
            d.renewed=0;
        } else if((d.low||d.high) && (!d.renewed || ms-d.renewed>=150)){
            SDL_RumbleGamepad(h,d.low,d.high,300);
            d.renewed=ms;
        }
        d.state.Gamepad=g;
        ++d.state.dwPacketNumber;
    }
    ReleaseSRWLockExclusive(&mutex);
    return changed;
}
extern "C" DWORD WINAPI tp_sdl_read(DWORD i,XINPUT_STATE* state){
    if(i>=4) return ERROR_DEVICE_NOT_CONNECTED;
    AcquireSRWLockShared(&mutex);
    bool ok=slots[i].handle!=nullptr;
    if(ok)*state=slots[i].state;
    ReleaseSRWLockShared(&mutex);
    return ok?ERROR_SUCCESS:ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI tp_sdl_rumble(DWORD i,XINPUT_VIBRATION* v){
    if(i>=4)return ERROR_DEVICE_NOT_CONNECTED;
    AcquireSRWLockExclusive(&mutex);
    auto& d=slots[i];
    bool ok=d.handle!=nullptr;
    if(ok && (d.low!=v->wLeftMotorSpeed || d.high!=v->wRightMotorSpeed)){
        d.low=v->wLeftMotorSpeed;
        d.high=v->wRightMotorSpeed;
        if(d.low||d.high)d.renewed=0;
    }
    ReleaseSRWLockExclusive(&mutex);
    return ok?ERROR_SUCCESS:ERROR_DEVICE_NOT_CONNECTED;
}
