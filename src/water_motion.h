#pragma once
/* WaterSurface and WaterFront carry the wave in their vertex buffers.
 * Their world transform only describes the camera. Match the fixed X/Z
 * grid in the game's two consecutive real meshes. A display pose must
 * never become the next source or modify the original upload. */
#include <stdint.h>
#include <string.h>

enum { TP_WATER_TOP_N = 51*17, TP_WATER_FRONT_N = 51*2 };
typedef struct {
    float p[4], normal[4], rgba[4];
} tp_water_vertex;
typedef struct {
    unsigned frame, valid;
    tp_water_vertex real[TP_WATER_TOP_N];
    unsigned visible_pair; /* Matched grid, including a static visible wave. */
} tp_water_previous;

static inline int tp_water_shape(unsigned n, unsigned indices) {
    return (n == TP_WATER_TOP_N && indices == 4800) ||
           (n == TP_WATER_FRONT_N && indices == 300);
}
static inline int tp_water_marker(tp_water_vertex v, unsigned n) {
    /* The oil meshes use the same index counts. Match the centre of the
     * confirmed water grid and its authored colour, independently of the
     * currently bound (unused) texture or the SPU's buffer address. */
    return v.p[0] > .054f && v.p[0] < .056f &&
        v.p[2] == (n == TP_WATER_TOP_N ? -.625f : .25f) &&
        v.rgba[0] == .5f && v.rgba[1] == .7f && v.rgba[2] == .9f;
}

/* Positive means dst contains a complete display mesh. The caller leaves
 * the original VB bound otherwise. The PS normalizes the normal itself. */
static inline int tp_water_half(tp_water_previous *prev, unsigned frame, unsigned n,
                                const void *src, void *dst, float *center) {
    prev->visible_pair = 0;
    if (!src || !dst || (n != TP_WATER_TOP_N && n != TP_WATER_FRONT_N)) return 0;
    const uint8_t *bytes = (const uint8_t *)src;
    tp_water_vertex middle;
    memcpy(&middle,bytes+(n/2)*sizeof(middle),sizeof(middle));
    if (!tp_water_marker(middle,n)) return 0;
    if (prev->frame == frame && prev->valid) {
        prev->valid = 0;
        return 0;
    }
    int pair = prev->valid && prev->frame+1 == frame;
    prev->frame = frame;
    prev->valid = 0;
    int visible = 0, changed = 0;
    for (unsigned i = 0; i < n; ++i) {
        tp_water_vertex b;
        memcpy(&b,bytes+i*sizeof(b),sizeof(b));
        if (!(b.p[1] >= -1.f && b.p[1] < 20.f &&
              b.rgba[3] >= 0.f && b.rgba[3] <= .401f)) return 0;
        for (unsigned j = 0; j < 3; ++j)
            if (!(b.normal[j] >= -1.01f && b.normal[j] <= 1.01f)) return 0;
        const tp_water_vertex *a = &prev->real[i];
        if (!pair) continue;
        if (a->p[0] != b.p[0] || a->p[2] != b.p[2] ||
            memcmp(a->rgba,b.rgba,3*sizeof(float)) ||
            b.p[1] > a->p[1]+1.25f || a->p[1] > b.p[1]+1.25f) {
            pair = 0;
            continue;
        }
        /* Ignore startup changes to normals or alpha on a flat, empty bin.
         * The base of the bin is Y=.4 on both water grids. */
        visible |= (a->rgba[3] > 0.f && a->p[1] > .4f) ||
                   (b.rgba[3] > 0.f && b.p[1] > .4f);
        changed |= a->p[1] != b.p[1] || a->rgba[3] != b.rgba[3] ||
                   memcmp(a->normal,b.normal,3*sizeof(float)) != 0;
    }
    prev->visible_pair = pair && visible;
    if (pair && visible && changed) {
        /* Write each mapped vertex once, without reading write-combined
         * upload memory. Identical arithmetic keeps the two rims aligned. */
        for (unsigned i = 0; i < n; ++i) {
            tp_water_vertex v;
            memcpy(&v,bytes+i*sizeof(v),sizeof(v));
            const tp_water_vertex *a = &prev->real[i];
            v.p[1] = .5f*(a->p[1]+v.p[1]);
            for (unsigned j = 0; j < 3; ++j)
                v.normal[j] = .5f*(a->normal[j]+v.normal[j]);
            v.rgba[3] = .5f*(a->rgba[3]+v.rgba[3]);
            memcpy((uint8_t *)dst+i*sizeof(v),&v,sizeof(v));
            if (center && i == n/2) {
                center[0] = a->p[1];
                center[1] = v.p[1];
                center[2] = middle.p[1];
            }
        }
    }
    memcpy(prev->real,src,n*sizeof(middle));
    prev->valid = 1;
    return pair && visible && changed;
}
