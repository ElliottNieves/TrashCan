#pragma once
#include <math.h>
#include <stddef.h>

// Stereo host output at 48 kHz, processed only after the game's mix and
// the user's output gain. Use samples already in the current 256-frame
// block, without moving the queue, altering PCM in guest memory or adding
// a delay. The previous per-sample saturator flattened each loud crest.
typedef struct { float gain; unsigned hold; } tp_audio_limiter;

static inline void tp_limit_stereo(tp_audio_limiter *state,float *pcm,size_t frames){
    if(!frames)return;
    float gain=state->gain>0.f?state->gain:1.f;
    const float ceiling=.96f;
    float peak=0.f;
    size_t first=frames;
    for(size_t i=0;i<frames;i++){
        float l=pcm[2*i],r=pcm[2*i+1];
        if(!isfinite(l))pcm[2*i]=l=0;
        if(!isfinite(r))pcm[2*i+1]=r=0;
        const float p=fmaxf(fabsf(l),fabsf(r));
        if(p>peak)peak=p;
        if(p*gain>ceiling && first==frames)first=i;
    }
    const float cap=peak>ceiling?ceiling/peak:1.f;
    if(cap==1.f && gain==1.f){state->gain=1.f;return;}
    // Reach the safe gain by the first overloaded stereo pair. Hold for
    // two blocks after the last loud block, then release over ~70 ms.
    const int attack=cap<gain;
    const float step=attack?(gain-cap)/(float)(first+1):0.f;
    if(attack || (cap<1.f && cap<=gain*1.015f))state->hold=512;
    for(size_t i=0;i<frames;i++){
        if(attack)gain=i>=first?cap:fmaxf(cap,gain-step);
        else if(state->hold)--state->hold;
        else{
            gain=fminf(cap,gain+(1.f-gain)*(1.f/3360.f));
            if(gain>.9998f)gain=cap;
        }
        pcm[i*2]*=gain;
        pcm[i*2+1]*=gain;
    }
    state->gain=gain;
}
