#pragma once
// Detect a steady Present limit just below 120, not isolated expensive
// draws. Two consecutive blocks must agree, and Present itself must be
// blocking. A new rate, unlocked presents or an irregular cadence releases
// the estimate. Never query a driver profile or change its settings.
struct PresentLimit {
    long long last=0,start=0,busy=0;
    unsigned n=0,candidate=0,rate=0,misses=0;
    unsigned observe(long long done,long long blocked,long long hz){
        const auto gap=done-last;
        last=done;
        if(gap<hz/130 || gap>hz/105){
            start=busy=0;n=candidate=0;
            if(rate && ++misses>=12)rate=0;
            return rate;
        }
        if(!n)start=done-gap;
        busy+=blocked;
        if(++n<60)return rate;
        const double measured=double(n)*hz/(done-start);
        const auto nearest=unsigned(measured+.5);
        const bool stable=nearest>=115 && nearest<120 &&
            measured>nearest-.12 && measured<nearest+.12 &&
            busy>(done-start)/5;
        n=0;busy=0;
        if(stable && nearest==candidate)rate=nearest;
        if(!stable && candidate==0)rate=0;
        candidate=stable?nearest:0;
        misses=0;
        return rate;
    }
};

// For a 30 Hz room at e.g. 117 FPS, one update in ten has only three
// display slots. Sample the camera at 1/3, 2/3 and the true endpoint
// instead of playing 1/4, 3/4 and the endpoint. The half bank stays intact
// as the fallback for a late scene or a switch back to two outputs.
struct RoomSamples {
    unsigned carry=0;
    bool prepare(unsigned limit,float *ratios){
        if(limit<115 || limit>=120){carry=0;return false;}
        carry+=120-limit;
        if(carry<30)return false;
        carry-=30;
        ratios[2]=4.f/3;
        ratios[3]=2.f/3;
        return true;
    }
};
