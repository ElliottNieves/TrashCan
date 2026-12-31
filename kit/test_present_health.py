"""Sustained slowdowns should be visible in play logs without per-frame traces."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(os.name=="nt" and CC.is_file(), "Requires Windows kit tools")
class PresentHealth(unittest.TestCase):
    def test_windows_and_rate_limit(self):
        with tempfile.TemporaryDirectory() as temp:
            fixture = Path(temp)/"health.cpp"
            exe = fixture.with_suffix(".exe")
            fixture.write_text(FIXTURE, encoding="ascii")
            subprocess.run([CC, "-std=c++17", "-Wall", "-Werror", "-O2", "-static", "-I",
                            ROOT/"src", fixture, "-o", exe], check=True)
            subprocess.run([exe],check=True,timeout=5)


FIXTURE = r"""
#include <cassert>
#include "present_health.h"
int main(){
    PresentHealth h;
    int t=0;
    auto run=[&](int target,int fps,int seconds){
        int reports=0;
        for(int i=0;i<fps*seconds;i++){
            t+=60000/fps;
            if(h.observe(i/2,target,60000,t-100,t-120,t-90,t-30,t-12,t))reports++;
        }
        return reports;
    };
    assert(run(60,60,3)==0);
    assert(run(60,20,1)==0);
    assert(run(60,60,3)==0);
    assert(run(60,20,5)==1);
    auto m=h.sample;
    assert(m.fps==20 && m.sourceHz==10 && m.late==m.frames);
    assert(m.peakMs==50 && m.copyMs==1 && m.presentMs==.2);
    assert(run(60,20,10)==1);
    assert(run(30,30,3)==0 && run(120,60,4)==0);
    h.previous=0;
    assert(run(60,20,1)==0);
    h.previous=0;
    assert(run(60,20,1)==0);
}
"""
