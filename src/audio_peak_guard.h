#ifndef TP_AUDIO_PEAK_GUARD_H
#define TP_AUDIO_PEAK_GUARD_H
#include <math.h>
#include <stddef.h>

/* Final finite stereo mix only, after host gain and before hard clipping.
 * A shared gain preserves L/R balance. The curve has unit slope at 0.90
 * and approaches 1.0. No history, lookahead or changes to guest data. */
static inline void tp_audio_peak_guard(float *stereo, size_t frames)
{
    for (size_t i = 0; i < frames; ++i, stereo += 2) {
        const float l = fabsf(stereo[0]), r = fabsf(stereo[1]);
        const float peak = l > r ? l : r;
        if (peak <= 0.90f || !isfinite(peak)) continue;
        const float limited = 1.0f - 0.01f / (peak - 0.80f);
        const float gain = (limited < 0.99999f ? limited : 0.99999f) / peak;
        stereo[0] *= gain;
        stereo[1] *= gain;
    }
}
#endif
