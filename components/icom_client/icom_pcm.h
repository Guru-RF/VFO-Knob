#pragma once
#include <stddef.h>
#include <stdint.h>

/* IC-7300MK2 LAN: the 960 mono samples in 20 ms arrive as 682 + 278.
 * Each datagram has its own 24-byte header and stream sequence numbers. */
enum { ICOM_PCM_MAX = 682 };

/* Speech-band PCM. Average adjacent samples before dropping every other
 * sample. Both packet sizes end on a pair boundary. */
static inline size_t icom_pcm_half(int16_t *pcm, size_t count)
{
    for (size_t i = 0; i < count / 2; ++i)
        pcm[i] = ((int32_t)pcm[2*i] + pcm[2*i+1]) / 2;
    return count / 2;
}

/* Expand in place, backwards so no unread microphone sample is overwritten.
 * Interpolate from the previous sample, including across frame boundaries. */
static inline void icom_pcm_double(int16_t *pcm, size_t count, int16_t previous)
{
    while (count) {
        size_t i = --count;
        int32_t x = pcm[i], prev = i ? pcm[i-1] : previous;
        pcm[2*i+1] = (int16_t)x;
        pcm[2*i] = (prev + x) / 2;
    }
}
