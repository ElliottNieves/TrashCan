"""Exercise SDL input handoff with a fake device. No SDL DLL or physical HID."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires Windows kit tools")
class GamepadPoll(unittest.TestCase):
    def test_driver_calls_never_own_the_read_lock(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder/"SDL3").mkdir()
            (folder/"SDL3/SDL.h").write_text(STUB, encoding="ascii")
            test = folder/"sample.cpp"
            test.write_text(FIXTURE, encoding="ascii")
            exe = test.with_suffix(".exe")
            subprocess.run([CC, "-std=c++17", "-Wall", "-Werror", "-O2", "-static",
                            "-I", folder, "-I", ROOT/"src", test, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=5)


STUB = r"""
#include <cassert>
using SDL_JoystickID = unsigned;
using Sint16 = short;
enum SDL_GamepadButton {
    SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH
};
enum { SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX,
       SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
       SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, SDL_INIT_GAMEPAD };
struct SDL_Gamepad { unsigned id; } device;
unsigned attached=1, calls, motor, duration;
bool pressed;
void checkUnlocked();
void SDL_SetHint(int,const char*){}
bool SDL_InitSubSystem(int){return true;}
const char* SDL_GetError(){return "stub";}
void SDL_SetGamepadEventsEnabled(bool){}
void SDL_SetJoystickEventsEnabled(bool){}
int SDL_AddGamepadMappingsFromFile(const char*){return 0;}
int SDL_GetVersion(){return 0;}
void SDL_UpdateGamepads(){checkUnlocked();}
unsigned* SDL_GetGamepads(int* count){
    checkUnlocked(); *count=attached?1:0; return &attached;
}
void SDL_free(unsigned*){}
SDL_Gamepad* SDL_OpenGamepad(unsigned id){checkUnlocked();device.id=id;return &device;}
const char* SDL_GetGamepadName(SDL_Gamepad*){checkUnlocked();return "test";}
bool SDL_GamepadConnected(SDL_Gamepad* h){checkUnlocked();return h->id==attached;}
void SDL_CloseGamepad(SDL_Gamepad*){checkUnlocked();}
bool SDL_GetGamepadButton(SDL_Gamepad*,int i){
    checkUnlocked();return pressed && i==SDL_GAMEPAD_BUTTON_SOUTH;
}
short SDL_GetGamepadAxis(SDL_Gamepad*,int i){
    checkUnlocked();return i==SDL_GAMEPAD_AXIS_LEFTY?-32768:32767;
}
void SDL_RumbleGamepad(SDL_Gamepad* h,WORD l,WORD r,unsigned ms){
    checkUnlocked();assert(h->id==1 && r==0);++calls;motor=l;duration=ms;
}
"""

FIXTURE = r"""
#include "gamepads.cpp"
void checkUnlocked(){
    assert(TryAcquireSRWLockExclusive(&mutex));
    ReleaseSRWLockExclusive(&mutex);
}
int main(){
    XINPUT_STATE state{};
    XINPUT_VIBRATION start{100,0},stop{};
    assert(tp_sdl_read(0,&state)==ERROR_DEVICE_NOT_CONNECTED);
    tp_sdl_update(true,1);
    assert(tp_sdl_read(0,&state)==ERROR_SUCCESS && state.dwPacketNumber==1);
    assert(state.Gamepad.sThumbLY==32767 && state.Gamepad.bRightTrigger==255);
    assert(tp_sdl_rumble(1,&start)==ERROR_DEVICE_NOT_CONNECTED);
    assert(!tp_sdl_rumble(0,&start));
    pressed=true;
    tp_sdl_update(true,3);
    assert(!tp_sdl_read(0,&state) && state.dwPacketNumber==2);
    assert(state.Gamepad.wButtons==XINPUT_GAMEPAD_A);
    assert(calls==1 && motor==100 && duration==300);
    tp_sdl_update(true,152);assert(calls==1);
    tp_sdl_update(true,153);assert(calls==2);
    tp_sdl_update(false,154);assert(calls==3 && !motor && !duration);
    tp_sdl_update(true,155);assert(calls==3);
    tp_sdl_rumble(0,&start);tp_sdl_update(true,156);
    tp_sdl_rumble(0,&stop);tp_sdl_update(true,157);
    assert(calls==5 && !motor && !duration);
    tp_sdl_rumble(0,&start);
    attached=2;
    assert(tp_sdl_update(true,160));
    assert(calls==5 && !tp_sdl_read(0,&state) && state.dwPacketNumber==1);
    attached=0;
    assert(tp_sdl_update(true,162));
    assert(tp_sdl_read(0,&state)==ERROR_DEVICE_NOT_CONNECTED);
}
"""
