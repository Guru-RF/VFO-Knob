#pragma once
#include "pan_samples.h"

/* SmartSDR VITA-49 class 8003. Ask for twice the plot width and 256
 * vertical pixels. The wire values are big-endian Y coordinates from
 * the top, not power readings. Keep fragments from one frame only.
 * The radio ends each packet with a word of zeros and leaves the header's
 * trailer bit clear, so the bin count, not the length, says where bins end. */
enum { FLEX_BINS = 2 * PAN_WIDTH };
typedef struct {
    uint32_t frame;
    unsigned filled;
    bool started;
    uint8_t present[FLEX_BINS / 8], bins[FLEX_BINS];
} flex_fft_t;

static inline unsigned fft_be16(const uint8_t *p) { return p[0] * 256u + p[1]; }

static inline bool flex_fft_add(flex_fft_t *f, const uint8_t *p, size_t n)
{
    if (n < 12) return false;
    unsigned start = fft_be16(p), count = fft_be16(p + 2);
    if (!count || start + count > FLEX_BINS || fft_be16(p + 4) != 2 ||
        fft_be16(p + 6) != FLEX_BINS || n < 12 + 2 * count)
        return false;
    uint32_t id = (uint32_t)fft_be16(p + 8) << 16 | fft_be16(p + 10);
    if (!f->started || f->frame != id) {
        if (f->started && (int32_t)(id - f->frame) < 0) return false;
        f->started = true;
        f->frame = id;
        f->filled = 0;
        memset(f->present, 0, sizeof f->present);
    }
    if (f->filled == FLEX_BINS) return false;
    for (unsigned i = 0; i < count; ++i) {
        unsigned x = start + i;
        uint8_t mask = 1u << (x % 8);
        if (!(f->present[x / 8] & mask)) {
            f->present[x / 8] |= mask;
            f->filled++;
            unsigned y = fft_be16(p + 12 + 2 * i);
            f->bins[x] = y < 255 ? 255 - y : 0;  /* clipped at the floor */
        }
    }
    return f->filled == FLEX_BINS;
}
