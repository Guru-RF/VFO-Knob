#pragma once
#include <string.h>
#include "pan_samples.h"

/* LAN 27 00. Use the reported model, never a CI-V address or a family prefix.
 * wfview rigs/IC-7300MK2.rig gives SpectrumLenMax=475, SpectrumAmpMax=160. */
static inline unsigned scope_bins(const char *name)
{
    if (!strcmp(name, "IC-7610") || !strcmp(name, "IC-7760")) return 689;
    if (!strcmp(name, "IC-705") || !strcmp(name, "IC-9700") ||
        !strcmp(name, "IC-R8600") || !strcmp(name, "IC-905") ||
        !strcmp(name, "IC-7300MK2")) return 475;
    return 0;
}

/* The IC-9700 follows the selected band without reporting 07 D2.
 * Let pan_submit match the dial against either scope's frequency range. */
enum { SCOPE_EITHER = 2 };
static inline unsigned scope_rx(const char *name, unsigned n_rx, unsigned selected)
{
    if (!strcmp(name, "IC-9700")) return SCOPE_EITHER;
    return n_rx > 1 ? selected : 0;
}

/* CI-V reference guides, 27 00. The IC-905 uses six bytes for a frequency
 * in the 10 GHz band. A negative lower edge has F in its top nibble. */
static inline bool scope_bcd(const uint8_t *p, unsigned bytes, bool edge, int64_t *hz)
{
    int64_t f = 0;
    bool neg = edge && (p[bytes - 1] >> 4) == 15;
    if (neg) f = p[--bytes] & 15;
    if (f > 9) return false;
    while (bytes) {
        unsigned b = p[--bytes];
        if (b > 0x99 || (b & 15) > 9) return false;
        f = f * 100 + (b >> 4) * 10 + (b & 15);
    }
    *hz = neg ? -f : f;
    return true;
}

/* p begins after 27 00. Accept only a single, complete LAN division for
 * the selected receiver. The scope reports relative pixels, not dBm. */
static inline bool icom_pan_decode(pan_samples_t *s, const uint8_t *p, size_t n,
                                  unsigned bins, unsigned rx, bool six)
{
    unsigned width = six ? 6 : 5;
    if (!bins || n < 15 || p[1] != 1 || p[2] != 1 || p[3] > 3) return false;
    if (p[0] > 1 || (rx != SCOPE_EITHER && p[0] != rx)) return false;
    bool edges = p[3] != 0;
    unsigned header = 5 + width + (edges ? width : 5);
    if (n != header + bins || p[header - 1]) return false;
    int64_t a, b;
    if (!scope_bcd(p + 4, width, edges, &a) ||
        !scope_bcd(p + 4 + width, edges ? width : 5, false, &b)) return false;
    int64_t span = edges ? b - a : b * 2;
    int64_t center = edges ? a + span / 2 : a;
    if (span <= 0 || span > 50000000 || center <= 0 || center > 10500000000LL) return false;
    unsigned scale = bins == 689 ? 200 : 160;
    for (unsigned i = header; i < n; ++i)
        if (p[i] > scale) return false;
    *s = (pan_samples_t){ .bins = p + header, .count = bins, .scale = scale,
                          .low = -135, .high = -45, .center = center, .span = span };
    return true;
}
