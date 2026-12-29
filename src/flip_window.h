#pragma once
/* Host scheduling only. Count actual clock calls, not time since the last
 * guest frame was requested. A failed second-tick service can finish
 * the same real request on the third tick, never later. */
typedef struct {
    unsigned ticks, pairs, progress;
    unsigned char recent, valid, timely, attempted;
} tp_flip_window;
static inline void tp_window_tick(tp_flip_window *w){
    if(w->ticks<4)++w->ticks;
}
// A flip that latched at tick three can still have been ready inside
// tick two's service budget. Only use the measured request for that flip.
static inline int tp_window_in_budget(long long third,long long request,long long hz){
    if(hz<1000 || third<=0 || request<=0 || request>=third)return 0;
    long long after=request-(third-hz/60);
    return after>=0 && after<hz*12/1000;
}
static inline void tp_window_complete(tp_flip_window *w,int timely){
    // Keep a short history. A cut, a single tick or a long pause
    // discards the whole run, even when prior flips were all pairs.
    if(w->ticks==2 || w->ticks==3) {
        w->recent=((w->recent<<1)|(w->ticks==3))&31;
        w->timely=((w->timely<<1)|(w->ticks==3 && timely))&31;
        if(w->valid<5)++w->valid;
    } else w->timely=w->recent=w->valid=0;
    if(w->ticks==2){
        if(w->pairs<4)++w->pairs;
    }else w->pairs=0;
    w->attempted=0;
    w->progress=w->ticks=0;
}
static inline int tp_window_eligible(const tp_flip_window *w){
    return w->ticks==2 && w->pairs==4 && w->progress;
}
static inline int tp_window_retry(const tp_flip_window *w){
    if(!w->progress || w->ticks!=2 || !w->recent)return 0;
    // A cut clears all evidence. Two consecutive, timestamped
    // near misses establish fresh evidence during recovery.
    if(w->valid!=5)return w->valid>=2 && (w->timely&3u)==3u;
    // A run of three-tick latches must not lock out recovery forever.
    // Require at least two paired or demonstrably recoverable flips.
    // A real three-tick source won't have early requests to qualify.
    unsigned paired=(~w->recent|w->timely)&31u;
    return (paired & (paired-1))!=0;
}
static inline int tp_window_followup(const tp_flip_window *w){
    return w->progress && w->ticks==3 && w->attempted;
}
static inline long long tp_window_remaining(long long due,long long now,long long hz,int followup){
    /* Never consume another virtual blank. A slow FIFO drain can exceed
     * this deadline on its own, in which case no further retry is made. */
    return hz*(followup?8:12)/1000-(now-due);
}
