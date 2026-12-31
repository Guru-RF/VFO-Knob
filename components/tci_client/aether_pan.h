#pragma once
#include <math.h>
#include "audio_out.h"
#include "pan_samples.h"

/* AetherSDR TciServer::onWaterfallRowReady and OpenX6X00 over WiFi.
 * Words 8 and 9 of the TCI header are the two edges in Hz. */
enum { AETHER_SPECTRUM = 4 };
_Static_assert(sizeof(tci_audio_hdr_t) == 64 && sizeof(float) == 4, "TCI spectrum layout");

static inline bool aether_pan_header(const tci_audio_hdr_t *h, size_t bytes, unsigned trx)
{
    return h->type == AETHER_SPECTRUM && h->receiver == trx &&
           h->format == TCI_AUDIO_FMT_FLOAT32 && h->channels == 1 &&
           !h->sample_rate && !h->codec && h->length && h->length <= UINT16_MAX &&
           bytes == sizeof *h + h->length * sizeof(float) &&
           h->reserved[1] > h->reserved[0] && h->reserved[1] - h->reserved[0] <= INT32_MAX;
}

/* Compact the float32 dBm payload in place in the PSRAM receive buffer. */
static inline bool aether_pan_decode(pan_samples_t *out, uint8_t *frame, size_t bytes,
                                     unsigned trx, int low, int high)
{
    const tci_audio_hdr_t *h = (const tci_audio_hdr_t *)frame;
    if (bytes < sizeof *h || !aether_pan_header(h, bytes, trx) || low >= high) return false;
    uint8_t *bins = frame + sizeof *h;
    float scale = 255.0f / (high - low);
    for (unsigned i = 0; i < h->length; ++i) {
        float dbm;
        memcpy(&dbm, bins + i * sizeof dbm, sizeof dbm);
        if (!isfinite(dbm)) return false;
        bins[i] = dbm <= low ? 0 : dbm >= high ? 255 : (uint8_t)((dbm - low) * scale + 0.5f);
    }
    uint32_t span = h->reserved[1] - h->reserved[0];
    *out = (pan_samples_t){ .bins = bins, .count = h->length, .scale = 255,
                            .low = low, .high = high, .span = span,
                            .center = h->reserved[0] + span / 2 };
    return true;
}
