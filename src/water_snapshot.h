#pragma once
/* NPUA80247 player-zero mesh layout. 0x143770 copies the leading row
 * from the padded WaterSurface grid to the upper WaterFront edge. Retain
 * the verified byte spans, including column padding, in guest byte order.
 * The renderer uses its existing prepared attribute offsets and indices. */
#include <stdint.h>
#include <string.h>

static inline int tp_water_use_snapshot(const char *value, int poses, int identity) {
    if (identity) return 0;
    return value ? !strcmp(value,"1") : poses;
}

enum {
    TP_WATER_GRID_OFFSET = 0x176740,
    TP_WATER_FACE_OFFSET = 0x1fe160,
    TP_WATER_GRID_BYTES = (59*16+51)*48,
    TP_WATER_FACE_BYTES = (51*2)*48,
    TP_WATER_HISTORY = 4
};
typedef struct {
    unsigned flip, valid;
    const uint8_t *original[2];
    uint8_t grid[TP_WATER_GRID_BYTES], face[TP_WATER_FACE_BYTES];
} tp_water_snapshot;

/* Call under the producer lock. Never collapse two different publications
 * for one request into an arbitrary winner. */
static inline void tp_water_publish(tp_water_snapshot *s, unsigned flip, const uint8_t *manager) {
    if (s->valid && s->flip == flip) {
        s->valid = 2;
        return;
    }
    s->flip = flip;
    s->valid = 1;
    s->original[0] = manager + TP_WATER_GRID_OFFSET;
    s->original[1] = manager + TP_WATER_FACE_OFFSET;
    memcpy(s->grid,s->original[0],sizeof(s->grid));
    memcpy(s->face,s->original[1],sizeof(s->face));
}

/* No look-ahead. An older, missing, or ambiguous epoch is never usable. */
static inline int tp_water_pick(const tp_water_snapshot *bank, unsigned request,
                                tp_water_snapshot *dst) {
    const tp_water_snapshot *s = &bank[(request-1u) % TP_WATER_HISTORY];
    if (!request || s->valid != 1 || s->flip != request-1u) {
        dst->valid = 0;
        return 0;
    }
    memcpy(dst,s,sizeof(*dst));
    return 1;
}
static inline const uint8_t *tp_water_stream(const tp_water_snapshot *s, unsigned part,
                                              const uint8_t *position, unsigned span) {
    if (s->valid != 1 || part > 1 || position != s->original[part]) return NULL;
    if (part) return span == TP_WATER_FACE_BYTES ? s->face : NULL;
    return span == TP_WATER_GRID_BYTES ? s->grid : NULL;
}
