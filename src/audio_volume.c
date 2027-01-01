#include "audio_volume.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

static atomic_uint levels;

static unsigned percent(int value){
    return value<0 ? 0 : value>100 ? 100 : (unsigned)value;
}

static unsigned pack(int master,int music,int effects){
    /* Reserve zero for initialisation. Muting all buses is a valid edit. */
    return 0x01000000u | percent(master) | (percent(music)<<8) | (percent(effects)<<16);
}

static int setting(const char* name){
    const char* s=getenv(name);
    if(!s)return 100;
    /* Match the overlay's envInt parsing and range checks. */
    char* end=NULL;
    long value=strtol(s,&end,10);
    return end!=s && !*end && value>=0 && value<=100 ? (int)value : 100;
}

void tp_audio_set_volumes(int master,int music,int effects){
    atomic_store_explicit(&levels,pack(master,music,effects),memory_order_relaxed);
}

unsigned tp_audio_volumes(void){
    unsigned v=atomic_load_explicit(&levels,memory_order_relaxed);
    if(v)return v;
    unsigned initial=pack(setting("TP_MASTER_VOLUME"),setting("TP_MUSIC_VOLUME"),
                          setting("TP_EFFECTS_VOLUME"));
    if(atomic_compare_exchange_strong_explicit(&levels,&v,initial,
                                              memory_order_relaxed,memory_order_relaxed))
        return initial;
    return v;
}

/* Apply master after the limiter and clip. Only the submitted samples change.
 * Fade live adjustments over one block to avoid a step in the waveform. */
void tp_audio_master(float* stereo,unsigned frames){
    static _Thread_local int previous=-1;
    if(!frames)return;
    const int target=(int)(tp_audio_volumes()&255u);
    const int start=previous<0 ? target : previous;
    previous=target;
    if(start==target){
        if(target==100)return;
        if(!target){
            memset(stereo,0,2*frames*sizeof(*stereo));
            return;
        }
        const float scale=target/100.f;
        for(unsigned i=0;i<2*frames;i++)stereo[i]*=scale;
        return;
    }
    for(unsigned i=0;i<frames;i++){
        const float gain=(start+(target-start)*(float)(i+1)/frames)/100.f;
        stereo[2*i]*=gain;
        stereo[2*i+1]*=gain;
    }
}
