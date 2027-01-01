#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* All three percentages travel in one snapshot, even during a live reset. */
void tp_audio_set_volumes(int master,int music,int effects);
unsigned tp_audio_volumes(void);
void tp_audio_master(float* stereo,unsigned frames);

static inline unsigned tp_music_volume(unsigned levels) { return (levels>>8)&255u; }
static inline unsigned tp_effects_volume(unsigned levels) { return (levels>>16)&255u; }

#ifdef __cplusplus
}
#endif
