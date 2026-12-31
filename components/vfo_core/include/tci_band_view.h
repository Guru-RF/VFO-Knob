#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>

// Same receive limits as the knob's band indicator. All calculations in Hz.
typedef struct { const char *name; int64_t lo, hi; } pan_band_t;
static const pan_band_t pan_bands[] = {
        { "160m", 1810000, 2000000 }, { "80m", 3500000, 3800000 },
        { "60m", 5351000, 5367000 }, { "40m", 7000000, 7200000 },
        { "30m", 10100000, 10150000 }, { "20m", 14000000, 14350000 },
        { "17m", 18068000, 18168000 }, { "15m", 21000000, 21450000 },
        { "12m", 24890000, 24990000 }, { "10m", 28000000, 29700000 },
        { "6m", 50000000, 54000000 }, { "2m", 144000000, 148000000 },
        { "70cm", 430000000, 440000000 }, { "23cm", 1240000000, 1300000000 },
        { "13cm", 2300000000LL, 2450000000LL }, { "6cm", 5650000000LL, 5925000000LL },
        { "3cm", 10000000000LL, 10500000000LL }
    };
enum { PAN_BAND_COUNT = sizeof pan_bands / sizeof pan_bands[0] };
static inline const pan_band_t *pan_band(int64_t hz)
{
    for (int i = 0; i < PAN_BAND_COUNT; ++i)
        if (hz >= pan_bands[i].lo && hz <= pan_bands[i].hi) return &pan_bands[i];
    return NULL;
}

typedef struct { uint32_t width; int32_t left; } pan_view_t;
static inline pan_view_t pan_view(int64_t vfo, int64_t dds, uint32_t full, int side_khz)
{
    const pan_band_t *band = pan_band(vfo);
    int32_t edge = -(int32_t)(full / 2);
    pan_view_t view = { full, edge };
    if (!dds || side_khz < 0 || (!side_khz && !band)) return view;
    uint32_t width = side_khz ? (uint32_t)side_khz * 2000u : (uint32_t)(band->hi - band->lo);
    if (width >= full) return view;
    // SpecHPSDR limits zoom to 100:1. Keep the viewport inside RX coverage.
    if (width < (full + 99) / 100) width = (full + 99) / 100;
    int64_t center = side_khz ? vfo : (band->lo + band->hi) / 2;
    int64_t left = center - width / 2 - dds;
    int64_t rightmost = (int64_t)edge + full - width;
    view.width = width;
    view.left = left < edge ? edge : left > rightmost ? (int32_t)rightmost : (int32_t)left;
    return view;
}

// Inverse of Thetis SpecHPSDR's logarithmic zoom slider.
static inline double pan_zoom(uint32_t full, uint32_t width)
{
    if (!full || width >= full) return 0;
    return (pow(10.0, (1.0 - (double)width / full) / 0.99) - 1.0) / 9.0;
}
