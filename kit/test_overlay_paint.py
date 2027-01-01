"""Verify navigation and metric-only repaints against full settings pages."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT / ".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(os.name == "nt" and CXX.is_file(), "Requires the Windows kit compiler")
class OverlayPaint(unittest.TestCase):
    def test_partial_rows(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "test.cpp"
            source.write_text(FIXTURE, encoding="ascii")
            exe = source.with_suffix(".exe")
            subprocess.run([CXX, "-std=c++20", "-O2", "-static", "-I", ROOT/"src",
                            source, "-o", exe, "-lgdiplus", "-luser32", "-lole32"], check=True)
            subprocess.run([exe], check=True)


FIXTURE = r"""
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cassert>
#include <memory>
#include <objidl.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include "live_settings.h"
#include "overlay_art.h"
void tp_fullscreen(HWND){}
extern "C" void tp_motors_off(){}

static void compare(){
    using namespace tp_live;
    OverlayFonts fonts;
    constexpr int pitch=panelW*4;
    auto full=std::make_unique<BYTE[]>(pitch*panelH);
    auto part=std::make_unique<BYTE[]>(pitch*panelH);
    auto &s=state();
    s.height=2160;s.maxRate=120;s.vrrSupport=true;
    for(int page=Display;page<=Keyboard;++page){
        selectPage(page);
        const int h=panelHeight(page),n=lastRow(page);
        int previous=-1;
        for(int i=0;i<=n+2;i++){
            int row=i<=n?i:0;
            selectRow(row);
            for(int j=0;j<2;j++){
                Gdiplus::Bitmap bitmap(panelW,h,pitch,PixelFormat32bppPARGB,j?part.get():full.get());
                Gdiplus::Graphics g(&bitmap);
                OverlayArt painter{g,fonts,page,row,j?previous:-1};
                painter.paint(panelW,h,true,59.1+.1*i,30,17.4,j && previous==row);
            }
            assert(!memcmp(part.get(),full.get(),pitch*h));
            previous=row;
        }
    }
    selectPage(Display,Rate);
    const auto before=s.revision.load();
    s.rateEntry=144;
    selectRow(0);
    assert(s.rateEntry==-1 && s.revision!=before);
    for(int row=0;row<rows(Sound);row++){
        selectPage(Sound,row);
        const int h=panelHeight(Sound);
        auto draw=[&](BYTE *buffer,bool strip){
            Gdiplus::Bitmap bitmap(panelW,h,pitch,PixelFormat32bppPARGB,buffer);
            Gdiplus::Graphics g(&bitmap);
            OverlayArt painter{g,fonts,Sound,row,strip?row:-1};
            painter.paint(panelW,h,true,60,30,16.8,false,strip);
        };
        draw(part.get(),false);
        (row==0?s.master:row==1?s.music:s.effects)=15;
        draw(part.get(),true);
        draw(full.get(),false);
        assert(!memcmp(part.get(),full.get(),pitch*h));
    }
}
int main(){
    ULONG_PTR token=0;
    Gdiplus::GdiplusStartupInput si;
    assert(Gdiplus::GdiplusStartup(&token,&si,nullptr)==Gdiplus::Ok);
    compare();
    Gdiplus::GdiplusShutdown(token);
}
"""
