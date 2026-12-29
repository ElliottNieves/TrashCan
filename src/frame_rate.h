#pragma once
// Physical bank 0 is the real image, 1 is the half pose. Extra banks run
// front to back in time, omitting the middle. Keep even counts so both
// the older motion path and the new scheduler have an exact centre pose.
#define TP_VIEW_LIMIT 64u
static inline unsigned tp_view_for_phase(unsigned phase,unsigned n){
    if(phase==n)return 0;
    if(phase==n/2)return 1;
    return phase<n/2?phase+1:phase;
}
static inline float tp_pose_ratio(unsigned bank,unsigned n){
    unsigned phase=bank==1?n/2:bank<=n/2?bank-1:bank;
    return (float)(2*(n-phase))/(float)n;
}
#ifdef __cplusplus
#include <cstdlib>
namespace tp_rates {
constexpr int presets[]={
#include "display_rates.inc"
};
inline int requested(){
    if(auto value=std::getenv("TP_OUTPUT_RATE")){
        char *end=nullptr;
        long n=std::strtol(value,&end,10);
        if(end!=value && !*end && (n==0 || (n>=30 && n<=1000)))return int(n);
    }
    return std::getenv("TP_POSE120")?120:std::getenv("TP_POSE60")?60:30;
}
inline int advance(int current,int direction,int launch,int ceiling){
    // 0 means unlimited. Include a non-preset launch rate exactly once.
    int low=0,high=1001,largest=30;
    auto consider=[&](int n){
        if(n<30 || n>ceiling)return;
        if(n<current && n>low)low=n;
        if(n>current && n<high)high=n;
        if(n>largest)largest=n;
    };
    for(int n:presets)consider(n);
    consider(launch);
    if(direction>0)return current==0?30:high<=1000?high:0;
    return current==0?largest:low;
}
}
#endif
