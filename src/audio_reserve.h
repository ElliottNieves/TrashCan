#pragma once
#include <stdint.h>
#include "audio_pace.h"

/* The shared Windows endpoint can consume 480 frames in a single pull.
 * Allow one extra 256-frame block below the normal high-water mark for
 * scheduling jitter. Leave the real queue, clock and full-queue gate alone.
 * Use the original policy on endpoints too small for a full high watermark
 * plus an incoming block. */
static inline unsigned tp_audio_pace_depth(unsigned queued_frames,
                                           unsigned capacity, int reserve) {
    unsigned blocks=queued_frames/256u;
    if(reserve && capacity>=256u*(AUDIO_PACE_QUEUE_HI_BLOCKS+1u) &&
       blocks==AUDIO_PACE_QUEUE_LO_BLOCKS)
        return AUDIO_PACE_QUEUE_LO_BLOCKS-1u;
    return blocks;
}
