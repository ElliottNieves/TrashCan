#pragma once
// The display thread is the sole owner. Keep a short active tail after the
// high-resolution timer. Widen it immediately when timer delivery gets worse,
// then require a window of prompt wakes before shortening it again.
struct PresentWait {
    long long ceiling=0, guard=0, floor=0, headroom=0, peak=0;
    unsigned samples=0;
    bool adaptive=false;
    void init(long long hz,bool guarded,bool highResolution){
        ceiling=guard=hz/(guarded?600:1000);
        floor=hz/2500;       // at least 400 us for interference after wake
        headroom=hz/4000;
        adaptive=highResolution;
        peak=0;samples=0;
    }
    void woke(long long deliveryDelay){
        if(!adaptive)return;
        const long long required=deliveryDelay>=ceiling-headroom?ceiling:
            deliveryDelay<=floor-headroom?floor:deliveryDelay+headroom;
        if(required>guard)guard=required;
        if(required>peak)peak=required;
        if(++samples>=32){
            // No more than 250 us of reduction per window.
            guard=guard-headroom>peak?guard-headroom:peak;
            peak=0;samples=0;
        }
    }
};
