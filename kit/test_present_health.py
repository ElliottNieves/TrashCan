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
#include "frame_rate.h"
int main(){
    const uint64_t mib=1ull<<20;
    using tp_rates::fitViews;
    using tp_rates::canStageSamples;
    const uint64_t room=1024*mib+2*tp_rates::viewBytes(3840,2160,4);
    assert(canStageSamples(2,3840,2160,4,room));
    assert(!canStageSamples(2,3840,2160,4,room-1));
    assert(!canStageSamples(4,3840,2160,4,room));
    assert(!canStageSamples(1,1920,1080,2,0));
    assert(!canStageSamples(1,1920,1080,0,room));
    assert(!canStageSamples(0,1920,1080,2,room));
    assert(!canStageSamples(2,0,1080,4,room));
    assert(!canStageSamples(2,65535,65535,4,~uint64_t(0)));
    assert(canStageSamples(4,3840,2160,4,12288*mib));
    assert(fitViews(4,3840,2160,4,3250*mib)==2);
    assert(fitViews(4,3840,2160,4,7168*mib)==4);
    assert(fitViews(4,1920,1080,4,2048*mib)==4);
    assert(fitViews(TP_VIEW_LIMIT,3840,2160,4,0)==2);
    assert(fitViews(TP_VIEW_LIMIT,3840,2160,4,8192*mib)==4);
    for(unsigned n=2;n<=TP_VIEW_LIMIT;n+=2){
        unsigned previous=0;
        for(unsigned mb=0;mb<32000;mb+=64){
            unsigned views=fitViews(n,3840,2160,4,mb*mib);
            assert(views>=previous && views>=2 && !(views&1) && views<=n);
            assert(fitViews(n,3840,2160,0,mb*mib)>=views);
            previous=views;
        }
    }
    PresentHealth h;
    PresentGap gap;
    auto check=[&](int tick,bool moving=true,bool ok=true,int ready=0){
        return gap.observe(ok,moving,1000,ready,tick-6,tick-4,tick-1,tick);
    };
    assert(!check(100,false) && !check(300,false));
    assert(check(350,true,true,330));
    assert(gap.sample.gapMs==50 && gap.sample.sourceWaitMs==30);
    assert(gap.sample.displayMs==2 && gap.sample.presentMs==1);
    assert(!check(600) && !check(3200) && !check(5301));
    assert(!check(5350));
    assert(check(5400) && gap.sample.sourceWaitMs==0);
    assert(!check(14000) && !check(14100,true,false) && !check(14200));
    assert(check(14300,false));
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
