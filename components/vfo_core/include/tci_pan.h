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
bool pan_read(pan_line_t *line, int64_t *dds);
