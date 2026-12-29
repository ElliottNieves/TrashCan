#pragma once
#include "refresh_fit.h"
// Build the list on the renderer thread before any geometry for this
// source update. Copy it into the immutable snapshot for the display thread.
// Times are fractions of a single source interval, not rounded milliseconds.
struct ViewOrder {
    int rate=-1;
    bool thirds=false;
    unsigned count=0;
    struct Sample {unsigned bank;float t;} sequence[TP_VIEW_LIMIT]{};
    void append(unsigned bank,float at){sequence[count++]={bank,at};}
    bool copyBank(unsigned bank,unsigned views)const{
        // The midpoint carries history and is also a fallback on late frames.
        // At 120 Hz the four-bank presenter can override a 60 Hz prediction.
        if(bank<=1 || rate<=0 || (rate==120 && views==4))return true;
        if(rate==30 || rate==60)return false;
        for(unsigned k=0;k<count;++k)if(sequence[k].bank==bank)return true;
        return false;
    }
};
struct ViewPlanner {
    int last=-1;
    unsigned carry=0,source=30;
    ViewOrder plan{};
    RoomSamples roomSamples{};
    bool inRoom=false;
    void prepare(int rate,unsigned views,float *ratios){
        plan.count=0;plan.rate=rate;plan.thirds=false;
        if(last!=rate)carry=0;
        last=rate;
        for(unsigned b=1;b<views;b++)ratios[b]=tp_pose_ratio(b,views);
        if(rate==0){
            for(unsigned phase=1;phase<=views;phase++)
                plan.append(tp_view_for_phase(phase,views),float(phase)/views);
            return;
        }
        // At e.g. 244 Hz the time of each of the eight or nine poses must
        // shift too, not just the number of times the swap chain presents.
        const unsigned r=unsigned(rate),step=source;
        unsigned extra=2;
        for(unsigned at=step-carry;at<=r;at+=step){
            float t=float(at)/float(r);
            if(at==r)plan.append(0,1.f);
            else if(2*at==r)plan.append(1,.5f);
            else if(extra<views){
                ratios[extra]=2.f*(1.f-t);
                plan.append(extra++,t);
            }else{
                // At the live session ceiling there may be no spare bank
                // for the fixed half or endpoint. Keep the requested time
                // slots, drawing the nearest available distinct poses.
                for(unsigned b=1;b<views;b++)ratios[b]=tp_pose_ratio(b,views);
                const unsigned count=std::min(views,(carry+r)/step);
                plan.count=0;
                unsigned previous=0;
                for(unsigned k=0;k<count;k++){
                    const unsigned time=step*(k+1)-carry;
                    const unsigned nearest=(time*views+r/2)/r;
                    const unsigned phase=std::min(views-(count-1-k),std::max(previous+1,nearest));
                    plan.append(tp_view_for_phase(phase,views),float(time)/r);
                    previous=phase;
                }
                break;
            }
        }
        carry=(carry+r)%step;
    }
    void cadence(unsigned next){
        if(next!=source){source=next;carry=0;}
    }
};
static thread_local ViewPlanner tp_planner;

