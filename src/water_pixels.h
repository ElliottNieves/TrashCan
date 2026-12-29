#pragma once
/* Metrics on two unmodified crops of the same scene attachment, bracketing
 * one draw. Ignore changes to alpha when testing for visible RGB changes. */
#include <stdint.h>

typedef struct {
    unsigned visible, strong, alpha, max_rgb, xmin, ymin, xmax, ymax;
    int64_t rgb[3];
} tp_water_pixels;

static inline tp_water_pixels tp_water_compare(const uint8_t *before, const uint8_t *after,
                                               unsigned w, unsigned h, unsigned pitch) {
    tp_water_pixels result = {0};
    for (unsigned y = 0; y < h; ++y) {
        const uint8_t *a = before + y * pitch;
        const uint8_t *b = after + y * pitch;
        for (unsigned x = 0; x < w; ++x, a += 4, b += 4) {
            result.alpha += a[3] != b[3];
            unsigned contrast = 0;
            for (unsigned c = 0; c < 3; ++c) {
                int diff = (int)b[c] - a[c];
                result.rgb[c] += diff;
                unsigned m = (unsigned)(diff < 0 ? -diff : diff);
                if (m > contrast) contrast = m;
            }
            if (contrast > result.max_rgb) result.max_rgb = contrast;
            if (!contrast) continue;
            ++result.visible;
            if (contrast <= 2) continue;
            if (!result.strong || x < result.xmin) result.xmin = x;
            if (!result.strong || x > result.xmax) result.xmax = x;
            if (!result.strong) result.ymin = y;
            result.ymax = y;
            ++result.strong;
        }
    }
    return result;
}
