#pragma once
#include "k4_parse.h"
#include "pan_samples.h"

/* K4 remote main PAN payload, little endian. MiniPAN (03) lacks geometry.
 * The sample-rate tier is in kHz, independent of the front panel crop. */
static inline bool k4_pan_decode(pan_samples_t *s, const uint8_t *p, size_t n)
{
    if (n <= K4_PAN_HEADER || p[0] != K4_PAY_PAN || p[4] != 0 ||
        n - K4_PAN_HEADER != (size_t)(p[5] | p[6] << 8)) return false;
    int64_t center;
    uint32_t rate;
    memcpy(&center, p + 11, sizeof center);
    memcpy(&rate, p + 19, sizeof rate);
    if (center <= 0 || center > UINT32_MAX || !rate || rate > 1000) return false;
    *s = (pan_samples_t){ .bins = p + K4_PAN_HEADER, .count = n - K4_PAN_HEADER, .scale = 255,
                          .low = -146, .high = 109, .center = center, .span = rate * 1000 };
    return true;
}
