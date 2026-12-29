#pragma once
// Diagnostic only. Sampling a live in-place list twice can overwrite the
// next PPU tick. Capture the exact staged input and PUT of each invocation,
// then run the serial reference entirely against these private records.
#include <stdint.h>
#include <string.h>
enum {TP_SAMPLE_BYTES=0x2df0};
typedef struct {
    uint32_t ea;
    int replay, inputs, puts, invalid, header_changed;
    uint8_t input[TP_SAMPLE_BYTES], output[TP_SAMPLE_BYTES], serial[TP_SAMPLE_BYTES];
} tp_water_sample;
extern __declspec(thread) tp_water_sample *tp_water_current;

static inline void tp_water_input(tp_water_sample *s, uint8_t *ls, const uint8_t *guest,
                                  uint32_t ea, uint32_t size) {
    if (ea!=s->ea || size!=TP_SAMPLE_BYTES || ++s->inputs!=1) {
        s->invalid=1;
        memset(ls,0,size);
        return;
    }
    if (s->replay) memcpy(ls,s->input,size);
    else {
        memcpy(ls,guest,size);
        memcpy(s->input,ls,size);
    }
}
static inline int tp_water_transfer(tp_water_sample *s,int put,const uint8_t *ls,
                                    const uint8_t *guest,uint32_t ea,uint32_t size) {
    if (!put || ea!=s->ea || size!=TP_SAMPLE_BYTES || ++s->puts!=1) s->invalid=1;
    else if (s->replay) memcpy(s->serial,ls,size);
    else {
        memcpy(s->output,ls,size);
        if (memcmp(s->input+4,guest+4,12)) s->header_changed=1;
    }
    return s->replay;
}
static inline int tp_water_valid(const tp_water_sample *s) {
    return !s->invalid && s->inputs==1 && s->puts==1;
}
