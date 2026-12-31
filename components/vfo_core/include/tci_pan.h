#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define PAN_WIDTH 304
typedef struct {
    int32_t left;
    uint32_t span;
    uint8_t level[PAN_WIDTH];
} pan_line_t;

// Thetis compact TD v1, RX1, raw 8-bit pixels. Header fields are little endian.
static inline bool pan_decode(pan_line_t *line, const uint8_t *p, size_t n)
{
    if (n != 18 + PAN_WIDTH || memcmp(p, "TD", 2) || p[2] != 1 || p[3] || p[4] || p[5] != 8) return false;
    uint32_t count, span;
    memcpy(&count, p + 14, 4);
    memcpy(&span, p + 10, 4);
    if (count != PAN_WIDTH || !span || span > INT32_MAX) return false;
    memcpy(&line->left, p + 6, 4);
    line->span = span;
    memcpy(line->level, p + 18, PAN_WIDTH);
    return true;
}

void pan_request(bool on);
// A NULL destination checks for a complete row without consuming it.
bool pan_read(pan_line_t *line, int64_t *dds);

/* openx6bt also defines VFO_RADIO_OPENX6X00. Only WiFi carries type 4. */
#define TCI_SPECTRUM_EVENT (VFO_RADIO_AETHERSDR || (VFO_RADIO_OPENX6X00 && VFO_HAS_PAN && !VFO_BT_RADIO))

#if VFO_HAS_PAN && (VFO_RADIO_ICOM || VFO_RADIO_MULTIFLEX)
bool pan_available(void);
#elif VFO_RADIO_K4 || VFO_RADIO_THETISSDR || TCI_SPECTRUM_EVENT
static inline bool pan_available(void) { return true; }
#else
static inline bool pan_available(void) { return false; }
#endif
