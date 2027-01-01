#pragma once
// Capture a single long interval even if the other frames were on time.
// Retain the boundary between a loading screen and the first animated
// frame. Ignore long holds on still pages and failed or occluded presents.
struct PresentGap {
    using Stamp=long long;
    Stamp previous=0,lastReport=0;
    bool animated=false;
    struct Sample {
        double gapMs,sourceWaitMs,displayMs,presentMs;
    } sample{};

    bool observe(bool ok,bool pose,Stamp hz,Stamp ready,Stamp started,
                 Stamp prepared,Stamp submitted,Stamp returned){
        const auto prior=previous;
        const bool moving=animated || pose;
        previous=ok?returned:0;
        animated=pose;
        if(!prior || !ok || !moving || returned<=prior || hz<=0)return false;
        const auto gap=returned-prior;
        if(gap>2*hz || gap*20<hz || (lastReport && returned-lastReport<5*hz))return false;
        lastReport=returned;
        const double ms=1000./hz;
        sample={gap*ms,ready>prior?(ready-prior)*ms:0.,
                (prepared-started)*ms,(returned-submitted)*ms};
        return true;
    }
};

// Display thread only. Use existing presentation timestamps instead of
// enabling per-draw profiling. Sample two consecutive seconds below 90%
// of the target, capped at 60 Hz so high-refresh driver caps stay quiet.
struct PresentHealth {
    using Stamp = long long;
    Stamp start=0,previous=0,lastReport=0,copy=0,present=0,peak=0;
    unsigned frames=0,sources=0,lastId=0,late=0;
    int target=0;
    bool low=false;
    struct Sample {
        double fps,sourceHz,peakMs,copyMs,presentMs;
        unsigned late,frames;
    } sample{};

    bool observe(unsigned id,int requested,Stamp hz,Stamp ready,Stamp due,
                 Stamp started,Stamp prepared,Stamp submitted,Stamp returned){
        const int goal=requested==0 || requested>60 ? 60 : requested;
        if(goal!=target || !previous || returned<=previous || returned-previous>2*hz){
            target=goal;
            start=previous=returned;
            lastId=id;
            frames=sources=late=0;
            copy=present=peak=0;
            low=false;
            return false;
        }
        ++frames;
        if(id!=lastId)++sources;
        lastId=id;
        if(ready>due)++late;
        copy+=prepared-started;
        present+=returned-submitted;
        if(returned-previous>peak)peak=returned-previous;
        previous=returned;
        if(returned-start<hz)return false;
        const double rate=double(hz)/double(returned-start);
        const bool slow=frames*rate<goal*.9;
        const bool report=slow && low && (!lastReport || returned-lastReport>=10*hz);
        if(report){
            lastReport=returned;
            const double ms=1000./hz;
            sample={frames*rate,sources*rate,peak*ms,copy*ms/frames,present*ms/frames,late,frames};
        }
        low=slow;
        start=returned;
        frames=sources=late=0;
        copy=present=peak=0;
        return report;
    }
};
