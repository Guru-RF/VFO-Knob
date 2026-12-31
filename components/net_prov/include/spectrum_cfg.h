#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "tci_band_view.h"

// Version 1 of the stored vector and the /api/spectrum payload.
// Span = kHz on each side, 0 automatic, -1 full, -2 inherit (bands only).
enum { SP_VIEW, SP_DEFAULT, SP_FPS, SP_SPEED, SP_PALETTE, SP_MIN, SP_MAX,
       SP_MARK, SP_FILTER, SP_BANDS, SP_COUNT = SP_BANDS + PAN_BAND_COUNT };
enum { SP_CLASSIC, SP_COMBINED, SP_PANORAMA };
typedef struct { int16_t v[SP_COUNT]; } spectrum_cfg_t;
static inline bool spectrum_valid(const spectrum_cfg_t *p)
{
    const int16_t *v = p->v;
    if (v[SP_VIEW] < 0 || v[SP_VIEW] > 2 || v[SP_DEFAULT] < -1 || v[SP_DEFAULT] > 10000 ||
        v[SP_FPS] < 10 || v[SP_FPS] > 30 || v[SP_FPS] % 5 ||
        v[SP_SPEED] < 0 || v[SP_SPEED] > 3 || v[SP_PALETTE] < 0 || v[SP_PALETTE] > 3 ||
        v[SP_MIN] < -200 || v[SP_MAX] > 200 || v[SP_MAX] - v[SP_MIN] < 5 ||
        (unsigned)v[SP_MARK] > 1 || (unsigned)v[SP_FILTER] > 1) return false;
    for (int i = SP_BANDS; i < SP_COUNT; i++)
        if (v[i] < -2 || v[i] > 10000) return false;
    return true;
}
static inline int spectrum_span(const spectrum_cfg_t *p, int64_t hz)
{
    const pan_band_t *b = pan_band(hz);
    int val = b ? p->v[SP_BANDS + (b - pan_bands)] : -2;
    return val == -2 ? p->v[SP_DEFAULT] : val;
}
uint32_t spectrum_read(spectrum_cfg_t *out);
bool spectrum_save(const spectrum_cfg_t *cfg, uint32_t expected);
