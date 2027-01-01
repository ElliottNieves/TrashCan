"""Exercise the actual menu message handler without injecting desktop input."""
import os
import shutil
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT / ".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(os.name == "nt" and CXX.is_file(), "Requires the Windows kit compiler")
class LiveMenu(unittest.TestCase):
    def test_live_controls(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path/"build-probe").mkdir()
            source, exe, ini = path/"menu.cpp", path/"build-probe/TrashCan.exe", path/"launcher.ini"
            source.write_text(FIXTURE, encoding="ascii")
            ini.write_text("size=1920x1080\nshadows\nmusicVolume=9\n", encoding="ascii")
            subprocess.run([CXX, "-std=c++20", "-O1", "-static", "-I", ROOT/"src",
                            source, "-o", exe, "-luser32"], check=True)
            shutil.copyfile(exe,path/"TrashCanLauncher.exe")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("TP_", "PAD_"))}
            env.update(TP_LAUNCHER_INI=str(ini), TP_INTERACTIVE="1", TP_MASTER_VOLUME="47",
                       TP_MUSIC_VOLUME="9", TP_EFFECTS_VOLUME="0", TP_QUIT_KEY="112")
            subprocess.run([exe], cwd=temp, env=env, timeout=10, check=True)
            lines = ini.read_text(encoding="ascii").splitlines()
            self.assertEqual(len(set(lines)), len(lines))
            for item in ("size=1920x1080", "shadows", "masterVolume=100", "musicVolume=100",
                         "effectsVolume=100", "quitKey=0", "menuKey=112"):
                self.assertIn(item, lines)
            self.assertNotIn("musicVolume=9", lines)
            report = (path/"report.txt").read_text().splitlines()
            self.assertEqual(report, ["3840,2160,60,4,1,1,2,85,4,312,587,299,188"])


FIXTURE = r"""
#define NOMINMAX
#include <cassert>
#include <fstream>
#include "live_settings.h"
using namespace tp_live;
static int gain[3],changes=0;
void tp_fullscreen(HWND){}
extern "C" void tp_motors_off(){}
extern "C" void tp_audio_set_volumes(int master,int music,int effects){
    ++changes;gain[0]=master;gain[1]=music;gain[2]=effects;
}
static void key(int k,LPARAM flags=0){assert(message(nullptr,WM_KEYDOWN,k,flags));}
static void padKey(WORD k){assert(message(nullptr,menuKey,k,0));}
static bool saved(const char *expected){
    std::ifstream file("launcher.ini");
    for(std::string line;std::getline(file,line);)if(line==expected)return true;
    return false;
}
static bool closed(){
    // A null HWND makes PostMessage target this test thread's message queue.
    MSG msg{};
    return PeekMessageW(&msg,nullptr,WM_CLOSE,WM_CLOSE,PM_REMOVE)!=0;
}
int main(int argc,char **argv){
    if(argc>1){
        if(argc!=4 || strcmp(argv[1],"--report") || strspn(argv[2],"0123456789")!=strlen(argv[2]))return 2;
        std::ofstream("report.txt",std::ios::app)<<argv[3]<<"\n";
        return 0;
    }
    auto &s=state();auto &p=tp_controls::profile();
    assert(!closed() && !p.quitKey && p.hotkey==VK_F1);
    s.ready=true;
    key(VK_F1);padKey(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    assert(s.open && s.page==Sound && s.master==47 && s.effects==0);
    key(VK_LEFT);assert(gain[0]==42 && gain[1]==9 && !gain[2] && saved("masterVolume=42"));
    HWND target=CreateWindowExW(0,L"STATIC",nullptr,0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    assert(target);s.window=target;
    key(VK_DOWN);key(VK_LEFT);key(VK_LEFT,1LL<<30);key(VK_LEFT);
    assert(!gain[1] && saved("musicVolume=4") && settingsTimer().window==target);
    message(target,WM_KEYUP,VK_LEFT,0);assert(!settingsTimer().window);
    assert(changes==3 && gain[1]==0 && saved("musicVolume=0"));
    padKey(XINPUT_GAMEPAD_DPAD_DOWN);padKey(XINPUT_GAMEPAD_DPAD_RIGHT);
    assert(gain[2]==5 && saved("effectsVolume=5"));
    key(VK_DOWN);assert(action(Sound,s.row)==ReportIssue);
    key(VK_DOWN);key(VK_RETURN);
    assert(gain[0]==100 && gain[1]==100 && gain[2]==100);
    s.width=panelW;s.tall=panelHeight(Sound);
    message(nullptr,WM_LBUTTONDOWN,0,MAKELPARAM(28+2*tabWidth,161));
    assert(s.page==Controls);
    key(VK_DOWN);key(VK_RETURN);key('Q');assert(s.invalid && s.capture);
    key(VK_F1);assert(s.invalid && s.capture);
    key(VK_F6);assert(!s.capture && p.quitKey==VK_F6 && saved("quitKey=117"));
    assert(!p.bindKey(0,VK_F6));
    key(VK_UP);key(VK_RETURN);key(VK_F6);assert(s.invalid && s.capture);
    key(VK_ESCAPE);key(VK_F1);assert(!s.open);
    key(VK_F6);key(VK_F6,1LL<<30);assert(s.open && s.confirmQuit && !closed());
    padKey(XINPUT_GAMEPAD_B);assert(!s.confirmQuit && !closed());
    padKey(XINPUT_GAMEPAD_A);assert(s.confirmQuit);
    message(nullptr,WM_KILLFOCUS,0,0);assert(!s.confirmQuit);
    key(VK_RETURN);key(VK_RETURN,1LL<<30);assert(!closed());
    key(VK_RETURN);assert(closed() && !closed());
    selectPage(Controls,QuitShortcut-Shortcut);key(VK_RETURN);
    assert(message(nullptr,WM_SYSKEYDOWN,VK_F4,1LL<<29));
    assert(message(nullptr,WM_SYSKEYDOWN,VK_F4,3LL<<29));
    assert(!s.capture && !p.quitKey && saved("quitKey=0"));
    assert(!message(nullptr,WM_SYSKEYDOWN,VK_F4,1LL<<29));
    selectPage(Keyboard);assert(p.bindKey(0,VK_F5));p.quitKey='Z';
    resetSection(nullptr,Keyboard);assert(!p.quitKey && saved("quitKey=0"));
    selectPage(Controls);resetSection(nullptr,Controls);
    key(VK_NEXT);assert(s.page==Cheats);key(VK_NEXT);assert(s.page==Display);
    s.tall=panelHeight(Display);
    for(int page=0;page<tabCount;++page){
        assert(action(page,rows(page))==ReportIssue && action(page,lastRow(page))==ExitGame);
        assert(panelHeight(page)<=panelH);
    }
    LPARAM point=MAKELPARAM(520,rowTop(resetRow(Display))+12);
    message(nullptr,WM_LBUTTONDOWN,0,point);assert(s.confirmQuit && !closed());
    key(VK_LEFT);assert(!s.confirmQuit && s.row==resetRow(Display));
    s.outputWidth=3840;s.outputHeight=2160;s.rate=60;s.aa=4;s.vrr=true;s.shadows=true;s.lens=2;
    s.drops=true;s.smash=true;s.rot=true;s.reach=true;
    s.reportStage=4;s.reportFlip=312;s.reportFps=587;s.reportSource=299;s.reportPeak=188;
    message(nullptr,WM_MOUSEMOVE,0,MAKELPARAM(345,rowTop(rows(Display))+12));
    assert(action(Display,s.row)==ReportIssue);
    key(VK_LEFT);key(VK_RIGHT);assert(!std::ifstream("report.txt"));
    padKey(XINPUT_GAMEPAD_A);
    for(int i=0;i<100 && !std::ifstream("report.txt");i++)Sleep(10);
    assert(s.open && !closed() && std::ifstream("report.txt"));
    assert(!s.saveError);
    selectPage(Sound);key(VK_LEFT,1LL<<30);
    assert(settingsTimer().window==target && saved("masterVolume=100"));
    assert(message(target,WM_TIMER,saveTimer,0) && saved("masterVolume=95"));
    key(VK_RIGHT,1LL<<30);message(target,WM_CLOSE,0,0);
    assert(!settingsTimer().window && saved("masterVolume=100"));
    s.window=nullptr;DestroyWindow(target);
}
"""
