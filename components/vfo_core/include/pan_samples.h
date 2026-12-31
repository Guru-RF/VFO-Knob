#pragma once
#include "tci_pan.h"
#include "tci_band_view.h"

/* A complete, low-to-high row borrowed from the radio until pan_submit
 * returns. Levels 0..scale cover low..high. Only the producer sees it. */
typedef struct {
    const uint8_t *bins;
    uint16_t count, scale;
    int16_t low, high;
    int64_t center;
    uint32_t span;
} pan_samples_t;

/* Use the same viewport as Thetis, but crop locally. Work in source bins,
 * preserving narrow peaks when several of them occupy one display pixel. */
static inline bool pan_resample(pan_line_t *out, const pan_samples_t *s,
                                int64_t vfo, int side, int low, int high)
{
    if (!s->bins || !s->count || !s->scale || s->high <= s->low || high <= low ||
        s->center <= 0 || !s->span || s->span > INT32_MAX || vfo <= 0) return false;
    pan_view_t view = pan_view(vfo, s->center, s->span, side);
    out->span = view.width;
    out->left = view.left;
    uint64_t start = (int64_t)view.left + s->span / 2;
    uint64_t pos = start * s->count * PAN_WIDTH;
    uint64_t step = (uint64_t)view.width * s->count;
    uint64_t div = (uint64_t)s->span * PAN_WIDTH;
    unsigned first = pos / div;
    int range = (high - low) * s->scale;
    for (unsigned x = 0; x < PAN_WIDTH; ++x) {
        pos += step;
        unsigned end = pos / div;
        int peak = s->bins[first];
        for (unsigned i = first + 1; i < end; ++i)
            if (s->bins[i] > peak) peak = s->bins[i];
        first = end;
        int v = (s->low - low) * s->scale + peak * (s->high - s->low);
        out->level[x] = v <= 0 ? 0 : v >= range ? 255 : (v * 255 + range / 2) / range;
    }
    return true;
}

bool pan_wanted(void);
void pan_submit(const pan_samples_t *samples, int64_t vfo, uint32_t now);
