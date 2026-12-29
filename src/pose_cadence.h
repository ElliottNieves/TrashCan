#pragma once
// At a switch from two-tick frames to singles, the previous paired
// endpoint can occupy this source's tick. Keep the new endpoint for
// the next slot and let the next two-tick interval absorb the shift.
static long long tp_endpoint_floor(long long next,long long phase,long long hz){
    long long minimum=phase+hz/60;
    return next<minimum ? minimum : next;
}
/* Display clock correction, in QPC units. A single delayed game update
 * should not force a whole extra display interval. Reserve about 1 ms
 * for a late copy, with a small slew while it is still on time. */
static long long tp_pose_recover(long long error, long long margin, long long hz){
    if(error<hz/150 || margin>=hz/250)return 0;
    long long shift=hz/1500-margin;
    if(shift<hz/1800)shift=hz/1800;
    if(shift>hz/60)shift=hz/60;
    return shift;
}

/* A game update can occasionally miss several clock ticks. Keep the pose
 * when the two game requests are consecutive and the source gap is bounded.
 * Refill only enough lead for the copy. Never add another simulation step. */
static int tp_pose_continuation(long long delta, long long previous, long long hz){
    return delta>=hz/48 && delta+previous>=hz/18 && delta<hz/10;
}
/* The menu can switch directly from two-tick frames to two consecutive
 * one-tick frames. When the second is already queued at the proposed
 * two-tick deadline, extending the first would present both together.
 * Allow a quarter tick of accumulated clock correction either way. */
static int tp_pose_tick_occupied(long long next,long long expected,
                                 long long following,long long hz){
    const long long slack=hz/240;
    const long long single=expected-hz/60;
    return next>=single-slack && next<=single+slack &&
           following>=expected-slack && following<=expected+slack;
}
/* On sustained three/four-tick frames the second render is already
 * recorded. Split the actual interval evenly. A single-tick menu,
 * long hold, or discontinuous pair must not produce a new pose. */
static long long tp_slow_pose_lead(long long span,long long delta,long long previous,long long hz){
    if(span<hz/24 || span>hz/14 || delta<hz/40 || delta>hz/12 ||
       previous<hz/48 || previous>hz/12)return 0;
    return span/2;
}
/* A slow room update can arrive just after the intended middle image
 * but still tens of milliseconds before the next guest-clock target.
 * In a sustained 30 Hz room the paired image is ready. Only move the
 * phase by the missing copy time. A negative result defers to the usual
 * cadence logic for transitions, long holds and single-tick animations. */
static inline long long tp_room_late_shift(int rate,unsigned pairs,long long gap,
        long long error,long long margin,long long hz){
    /* Six or seven refresh intervals can pass when all cores are busy.
     * Do not wait another 38 ms after the actual pair becomes available.
     * Keep a hard limit for long freezes or a discontinuous guest clock. */
    if(rate!=30 || pairs<3 || hz<4000 || gap<=0 || gap>hz/8 ||
       error<hz/120 || error>hz/10 || margin< -hz/12)return -1;
    if(margin>=hz/1000)return 0;
    return hz/1000-margin;
}
static long long tp_pose_late_shift(long long margin, long long hz){
    if(margin>=-hz/60 || margin<=-hz/15)return 0;
    return -margin+hz/1000;
}
