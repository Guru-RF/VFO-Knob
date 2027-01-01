/* TCI RX into the knob's stereo ring. OpenX6X00 sends 512 mono samples at
 * 24 kHz. They must play for 512 sample periods, with the same in each ear. */
#include "tiny.h"
#include "audio_out.h"

static int16_t out[1024];
static size_t used;
static void *s_ring = out;
static audio_stats_t s_stats;

#define pdTRUE 1
static int xRingbufferSend(void *ring, const void *data, size_t bytes, unsigned wait)
{
    CHECK(ring == out && wait == 0);
    if (bytes > sizeof out - used) return 0;
    memcpy((uint8_t *)out + used, data, bytes);
    used += bytes;
    return pdTRUE;
}

#include "audio_feed.inc"

static void play(unsigned channels, unsigned format, unsigned frames)
{
    struct {
        tci_audio_hdr_t h;
        union { int16_t i[1024]; float f[1024]; } samples;
    } pkt = { .h = { .type = TCI_AUDIO_TYPE_RX, .sample_rate = AUDIO_RATE_HZ,
                     .channels = channels, .format = format, .length = frames * channels } };
    int16_t want[1024];
    const bool fp = format == TCI_AUDIO_FMT_FLOAT32;
    for (unsigned i = 0; i < pkt.h.length; i++) {
        int16_t v = (int16_t)((int)i * 61 - 30000);
        if (fp) {
            pkt.samples.f[i] = v / 32768.0f;
            v = (int16_t)(pkt.samples.f[i] * 32767.0f);
        } else pkt.samples.i[i] = v;
        if (channels == 1) want[2 * i] = want[2 * i + 1] = v;
        else want[i] = v;
    }

    used = 0;
    memset(&s_stats, 0, sizeof s_stats);
    size_t len = sizeof pkt.h + pkt.h.length * (fp ? sizeof(float) : sizeof(int16_t));
    CHECK(audio_out_feed(&pkt, len));
    CHECK_EQ(used, frames * 4);
    CHECK(!memcmp(out, want, frames * 4));
    CHECK_EQ(s_stats.frames, 1);
    CHECK_EQ(s_stats.dropped, 0);
    CHECK_EQ(s_stats.channels, channels);

    /* A truncated packet must not put even the first chunk on the ring. */
    used = 0;
    CHECK(!audio_out_feed(&pkt, len - 1));
    CHECK_EQ(used, 0);
    CHECK_EQ(s_stats.frames, 1);
}

int main(void)
{
    CASE("OpenX6X00 mono int16");
    play(1, TCI_AUDIO_FMT_INT16, 512);
    CASE("mono float32 across the scratch buffer boundary");
    play(1, TCI_AUDIO_FMT_FLOAT32, 257);
    CASE("stereo keeps its left and right channels");
    play(2, TCI_AUDIO_FMT_INT16, 512);
    play(2, TCI_AUDIO_FMT_FLOAT32, 257);
    printf("%d checks, %d failed\n", t_run, t_fail);
    return t_fail ? 1 : 0;
}
