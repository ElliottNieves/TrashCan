#pragma once
#include <atomic>
// Three automatic marks and three player marks. Each starts on the
// following request. Only the marker is shared with the SPU workers.
class WorkMarks {
    std::atomic<unsigned> latest{0};
    unsigned level=0, presses=0; // renderer owns level, message pump owns presses
public:
    unsigned arm(unsigned r,unsigned draws){
        unsigned& n=draws ? level : presses;
        if(n>=3 || (draws && draws<1250+200*n) || r>=0xffffffu)return 0;
        unsigned old=latest.load();
        if(old && (r+1<(old>>8)+16))return 0;
        unsigned slot=(draws ? 1:4)+n;
        if(!latest.compare_exchange_strong(old,((r+1)<<8)|slot))return 0;
        ++n;
        return slot;
    }
    unsigned read(unsigned r,unsigned* base) const {
        unsigned value=latest.load();
        *base=value>>8;
        return r-*base<8 ? value&255u : 0;
    }
};
