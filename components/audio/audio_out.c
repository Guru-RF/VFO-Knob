#include "audio_out.h"
#include "board_pins.h"
#include "jack_level.h"
#include "mix_tap.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"

static const char *TAG = "audio";

/* ~0.5 s at 24 kHz stereo int16. Lives in PSRAM: it is streamed through, not
 * touched by DMA, so it has no business competing for internal RAM -- which is
 * the scarce resource that the display and WiFi are already fighting over.
 * A KiwiSDR's compressed frame is 2048 samples, 171 ms at its 12 kHz and 16 KB
 * here once it is at 24 kHz stereo: the kiwi firmware's ring holds four. */
#if VFO_RADIO_KIWI
#define RING_BYTES (64 * 1024)
#else
#define RING_BYTES (48 * 1024)
#endif
/* Wait for this much before starting playback, so a burst of jitter at the
 * start of a stream does not produce an immediate underrun. A FlexRadio is
 * often a routed hop or a VPN away, and its 10 ms packets come in bursts:
 * 85 ms ran dry every few seconds there, so that firmware keeps 170. A Kiwi's
 * frames come a whole one at a time: 8 KB would start on half of one and run
 * dry at the first late frame, so that firmware waits for one and a half. */
#if VFO_RADIO_MULTIFLEX
#define PREROLL_BYTES (16 * 1024)
#elif VFO_RADIO_KIWI
#define PREROLL_BYTES (24 * 1024)
#else
#define PREROLL_BYTES (8 * 1024)
#endif
/* A Kiwi's pre-roll grows, up to 0.7 s, while the network keeps breaking its
 * stream up, and eases back once it is calm (kiwi_sess.h's target_max): the
 * ring holds as much more as the pre-roll may grow by, so the room above it
 * stays what it was. */
#if VFO_RADIO_KIWI
#define PREROLL_MAX   (AUDIO_RATE_HZ * 700 / 1000 * 4)
#else
#define PREROLL_MAX   PREROLL_BYTES
#endif
#define RING_ALL      (RING_BYTES + PREROLL_MAX - PREROLL_BYTES)

static i2s_chan_handle_t s_tx;
static RingbufHandle_t   s_ring;
static volatile size_t   s_preroll = PREROLL_BYTES;     /* as it is set now */

/* A second receiver: a web SDR's audio (components/sdr_rx), mono at the same
 * 24 kHz, in a ring of its own with a longer pre-roll -- a web SDR is further
 * away and burstier than the radio. While one plays, the radio goes to the
 * left ear and the SDR to the right, each levelled to the same loudness, and
 * the balance fades between them. Without one, playback is as it always was.
 * Its pre-roll grows as a Kiwi's does, the ring with room for it. */
#define SDR_RING_BYTES (40 * 1024)          /* ~0.8 s of mono int16 */
#define SDR_PREROLL    (12 * 1024)          /* 250 ms */
#if VFO_HAS_SDR
#define SDR_PREROLL_MAX (AUDIO_RATE_HZ * 700 / 1000 * 2)
#else
#define SDR_PREROLL_MAX SDR_PREROLL         /* no web SDR on this firmware */
#endif
#define SDR_RING_ALL   (SDR_RING_BYTES + SDR_PREROLL_MAX - SDR_PREROLL)
#define MIX_FRAMES     240                  /* 10 ms blocks */
static RingbufHandle_t   s_sdr_ring;
static volatile bool     s_sdr_on, s_sdr_flush, s_sdr_mute;
static volatile int8_t   s_balance;         /* -100 radio .. 0 split .. +100 SDR */
static bool              s_sdr_playing;
static volatile size_t   s_sdr_preroll = SDR_PREROLL;
static audio_stats_t     s_sdr_stats;       /* its feeds, those let go, the times it ran dry */
typedef struct { float gain; } leveler_t;
static leveler_t         s_lv_radio = { 1.0f }, s_lv_sdr = { 1.0f };
static volatile uint8_t  s_vol = 40;
static volatile bool     s_playing;
static volatile bool     s_kick, s_flush;
static audio_stats_t     s_stats;
static int16_t           s_conv[1024];   /* scratch, playback task only */
static volatile audio_out_tap_t s_tap;

void audio_out_set_volume(uint8_t v) { s_vol = v > 100 ? 100 : v; }
void audio_out_set_tap(audio_out_tap_t tap) { s_tap = tap; }

/* The jack's level (jack_level.h): set from the page, played by the
 * playback task, which alone holds the frames held back. */
static volatile uint8_t      s_jack_db;
EXT_RAM_BSS_ATTR static jack_lim_t s_jack;
static bool                  s_jack_ahead;

void audio_out_set_jack_level(uint8_t db) { s_jack_db = jack_level_ok(db) ? db : 0; }

uint32_t audio_out_jack_delay_ms(void) { return s_jack_db ? JACK_AHEAD * 1000u / AUDIO_RATE_HZ : 0; }

/* `frames` of the jack's stereo, its VOLUME applied, at its level. Turned
 * on, held back from then -- a block of silence, once; turned off, what was
 * held back is not played. At 0 dB, nothing done. */
static void jack(int16_t *stereo, size_t frames)
{
    const uint8_t db = s_jack_db;
    if (db && !s_jack_ahead) jack_lim_reset(&s_jack);
    s_jack_ahead = db > 0;
    if (db) jack_lim_block(&s_jack, stereo, frames, jack_level_gain(db));
}

void audio_out_stats(audio_stats_t *st) { if (st) *st = s_stats; }

static volatile bool s_dac_mute;
static volatile size_t s_trim;      /* frames to keep, the oldest dropped; 0: none */

void audio_out_kick(void)  { s_kick = true; }
void audio_out_flush(void) { s_flush = true; }
void audio_out_dac_mute(bool on) { s_dac_mute = on; }
void audio_out_trim(size_t keep_frames) { s_trim = keep_frames ? keep_frames : 1; }

/* The jack's DMA, watched: the buffers it has finished, and the longest it
 * went between two. */
static volatile uint32_t     s_dma_done;
static volatile int64_t      s_dma_at, s_dma_gap;
static audio_out_hold_hook_t s_hold_hook;

void audio_out_set_hold_hook(audio_out_hold_hook_t fn) { s_hold_hook = fn; }

static bool on_dma_sent(i2s_chan_handle_t h, i2s_event_data_t *e, void *ctx)
{
    (void)h; (void)e; (void)ctx;
    const int64_t now = esp_timer_get_time();
    if (s_dma_at && now - s_dma_at > s_dma_gap) s_dma_gap = now - s_dma_at;
    s_dma_at = now;
    s_dma_done++;
    return false;
}

size_t audio_out_queued(void)
{
    return s_ring ? (RING_ALL - xRingbufferGetCurFreeSize(s_ring)) / 4 : 0;
}

size_t audio_out_room(void) { return RING_BYTES / 4; }
size_t audio_out_preroll(void) { return PREROLL_BYTES / 4; }
size_t audio_out_preroll_max(void) { return PREROLL_MAX / 4; }

void audio_out_set_preroll(size_t frames)
{
    size_t b = frames * 4;
    if (b < PREROLL_BYTES) b = PREROLL_BYTES;
    if (b > PREROLL_MAX)   b = PREROLL_MAX;
    s_preroll = b;
}

void audio_out_set_balance(int8_t b) { s_balance = b < -100 ? -100 : (b > 100 ? 100 : b); }

void audio_out_sdr(bool on)
{
    if (on == s_sdr_on) return;
    s_sdr_on = on;
    /* What is left belongs to the session just ended. The playback task drops
     * it: a byte ring has one reader at a time. */
    if (!on) s_sdr_flush = true;
}

void audio_out_sdr_mute(bool mute) { s_sdr_mute = mute; }

bool audio_out_feed_sdr(const int16_t *pcm, size_t n)
{
    if (!s_sdr_ring || !s_sdr_on || !pcm || !n) return false;
    if (xRingbufferSend(s_sdr_ring, pcm, n * 2, 0) != pdTRUE) {
        s_sdr_stats.dropped++;
        return false;
    }
    s_sdr_stats.frames++;
    return true;
}

size_t audio_out_sdr_queued(void)
{
    return s_sdr_ring ? (SDR_RING_ALL - xRingbufferGetCurFreeSize(s_sdr_ring)) / 2 : 0;
}

size_t audio_out_sdr_room(void) { return SDR_RING_BYTES / 2; }
size_t audio_out_sdr_preroll(void) { return SDR_PREROLL / 2; }
size_t audio_out_sdr_preroll_max(void) { return SDR_PREROLL_MAX / 2; }

void audio_out_sdr_set_preroll(size_t n)
{
    size_t b = n * 2;
    if (b < SDR_PREROLL)     b = SDR_PREROLL;
    if (b > SDR_PREROLL_MAX) b = SDR_PREROLL_MAX;
    s_sdr_preroll = b;
}

void audio_out_sdr_stats(audio_stats_t *st)
{
    if (!st) return;
    *st = s_sdr_stats;
    st->format      = TCI_AUDIO_FMT_INT16;
    st->sample_rate = AUDIO_RATE_HZ;
    st->channels    = 1;
}

static void drain(RingbufHandle_t r)
{
    size_t n;
    void  *p;
    while ((p = xRingbufferReceiveUpTo(r, &n, 0, SIZE_MAX)))
        vRingbufferReturnItem(r, p);
}

/* Up to `bytes` out of a byte ring, across its wrap. */
static size_t ring_take(RingbufHandle_t r, uint8_t *dst, size_t bytes)
{
    size_t got = 0;
    while (got < bytes) {
        size_t n = 0;
        uint8_t *p = xRingbufferReceiveUpTo(r, &n, 0, bytes - got);
        if (!p) break;
        memcpy(dst + got, p, n);
        vRingbufferReturnItem(r, p);
        got += n;
    }
    return got;
}

/* Each source towards the same loudness: quick to come down, slow to come
 * back up, holding through silence, within -14 to +18 dB. */
static void level(leveler_t *lv, float *x, int n)
{
    float e = 0;
    for (int i = 0; i < n; i++) e += x[i] * x[i];
    const float rms = sqrtf(e / n);
    if (rms > 60.0f) {
        float want = 3000.0f / rms;
        if (want < 0.2f) want = 0.2f;
        if (want > 8.0f) want = 8.0f;
        lv->gain += (want - lv->gain) * (want < lv->gain ? 0.3f : 0.01f);
    }
    for (int i = 0; i < n; i++) x[i] *= lv->gain;
}

static int16_t sat16(float v) { return v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : (int16_t)v); }

/* The radio's ring before a block is taken from it, whichever way it plays
 * -- alone, or mixed with an SDR's: a flush asked for, then a trim. What it
 * holds then, in bytes. */
static size_t radio_chores(void)
{
    if (s_flush) {
        s_flush = false;
        drain(s_ring);
        s_playing = false;
    }
    size_t buffered = RING_ALL - xRingbufferGetCurFreeSize(s_ring);
    /* Far behind: the oldest dropped down to what is to be kept, the
     * playing going on -- no pre-roll again, no hole. */
    if (s_trim) {
        const size_t keep = s_trim * 4;
        s_trim = 0;
        while (buffered > keep) {
            size_t got = 0;
            void  *q = xRingbufferReceiveUpTo(s_ring, &got, 0, buffered - keep);
            if (!q) break;
            vRingbufferReturnItem(s_ring, q);
            buffered -= got;
        }
    }
    return buffered;
}

/* One 10 ms block of the two sources mixed, or nothing when neither plays.
 * `rbuf`: what the radio's ring holds. */
static void mix_block(size_t rbuf)
{
    EXT_RAM_BSS_ATTR static int16_t radio[MIX_FRAMES * 2], sdr[MIX_FRAMES], out[MIX_FRAMES * 2];
    EXT_RAM_BSS_ATTR static float   fr[MIX_FRAMES], fs[MIX_FRAMES], fm[MIX_FRAMES * 2];

    const size_t sbuf = SDR_RING_ALL - xRingbufferGetCurFreeSize(s_sdr_ring);
    if (!s_playing) {
        /* A kick starts whatever is there, as without the SDR. */
        if (s_kick) { s_kick = false; s_playing = rbuf > 0; }
        if (!s_playing && rbuf >= s_preroll) s_playing = true;
    } else {
        s_kick = false;
    }
    if (!s_sdr_playing && sbuf >= s_sdr_preroll) s_sdr_playing = true;
    if (!s_playing && !s_sdr_playing) { vTaskDelay(pdMS_TO_TICKS(5)); return; }

    size_t got = s_playing ? ring_take(s_ring, (uint8_t *)radio, sizeof radio) : 0;
    if (s_playing && got < sizeof radio) { s_stats.underruns++; s_playing = false; }
    memset((uint8_t *)radio + got, 0, sizeof radio - got);
    got = s_sdr_playing ? ring_take(s_sdr_ring, (uint8_t *)sdr, sizeof sdr) : 0;
    if (s_sdr_playing && got < sizeof sdr) { s_sdr_stats.underruns++; s_sdr_playing = false; }
    memset((uint8_t *)sdr + got, 0, sizeof sdr - got);

    for (int i = 0; i < MIX_FRAMES; i++) {
        fr[i] = 0.5f * ((float)radio[2 * i] + (float)radio[2 * i + 1]);
        fs[i] = (float)sdr[i];
    }
    level(&s_lv_radio, fr, MIX_FRAMES);
    /* Not while transmitting: the SDR hears the over a second late, and from
     * a speaker the microphone would hear it too. Its ring runs on meanwhile,
     * so it comes back in time. */
    if (s_sdr_mute) memset(fs, 0, sizeof fs);
    else            level(&s_lv_sdr, fs, MIX_FRAMES);

    /* 0: radio left, SDR right. Towards -100 the radio takes the right ear
     * too, towards +100 the SDR the left: at either end one source alone. */
    const float b  = s_balance / 100.0f;
    const float lr = b > 0 ? 1.0f - b : 1.0f, ls = b > 0 ? b : 0.0f;
    const float rs = b < 0 ? 1.0f + b : 1.0f, rr = b < 0 ? -b : 0.0f;
    const uint8_t vol = s_vol;
    const audio_out_tap_t tap = s_tap;
    /* The tap's before the volume, which it applies itself (audio_out.h): at
     * full scale, which a strong source starting under the gain the leveller
     * still holds for a weak one passes -- that block comes down whole, not
     * clipped (mix_tap.h). Then the jack's, mixed again at its volume. */
    if (tap) {
        for (int i = 0; i < MIX_FRAMES; i++) {
            fm[2 * i]     = lr * fr[i] + ls * fs[i];
            fm[2 * i + 1] = rs * fs[i] + rr * fr[i];
        }
        mix_tap(out, fm, MIX_FRAMES * 2);
        tap(out, MIX_FRAMES, vol);
    }
    const float g = vol / 100.0f;
    for (int i = 0; i < MIX_FRAMES; i++) {
        out[2 * i]     = sat16(g * (lr * fr[i] + ls * fs[i]));
        out[2 * i + 1] = sat16(g * (rs * fs[i] + rr * fr[i]));
    }
    jack(out, MIX_FRAMES);
    if (s_dac_mute) memset(out, 0, sizeof out);
    size_t written = 0;
    i2s_channel_write(s_tx, out, sizeof out, &written, portMAX_DELAY);
}

/* Where the playback task waits, when it waits long: its queue, the headset's
 * tap, the jack's DMA. Logged only past 40 ms, at most every 10 s. */
static void stall_note(const char *what, int64_t us)
{
    static int64_t t_said;
    if (us < 40000) return;
    const int64_t now = esp_timer_get_time();
    if (now - t_said < 10000000) return;
    t_said = now;
    ESP_LOGW(TAG, "playback held %lld ms in %s", (long long)(us / 1000), what);
}

static void play_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_sdr_flush) {
            s_sdr_flush   = false;
            drain(s_sdr_ring);
            s_sdr_playing = false;
            s_lv_radio.gain = s_lv_sdr.gain = 1.0f;
        }
        /* The radio's flush and trim go either way: a receiver switched
         * while an SDR plays beside it is flushed then and there. */
        const size_t buffered = radio_chores();
        if (s_sdr_on) { mix_block(buffered); continue; }
        /* Pre-roll. Starting playback the instant the first bytes arrive means
         * the very next scheduling hiccup is an audible gap; waiting for a
         * cushion first costs a few tens of milliseconds once, at the start of
         * the stream, and nothing thereafter. The previous version had this
         * check with an empty body and underran about once a second. */
        if (!s_playing) {
            /* A kick starts whatever is there; one that finds nothing is
             * spent, so it cannot cut the next stream's pre-roll short. */
            if (s_kick) { s_kick = false; s_playing = buffered > 0; }
            if (!s_playing) {
                if (buffered < s_preroll) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
                s_playing = true;
            }
        } else {
            s_kick = false;
        }

        size_t n = 0;
        const int64_t t_q = esp_timer_get_time();
        uint8_t *p = xRingbufferReceiveUpTo(s_ring, &n, pdMS_TO_TICKS(60),
                                            sizeof s_conv);
        stall_note("its queue", esp_timer_get_time() - t_q);
        if (!p) {
            /* Ran dry: go back to buffering rather than stuttering along the
             * bottom of the ring. */
            if (s_playing) { s_stats.underruns++; s_playing = false; }
            continue;
        }

        int16_t *smp   = (int16_t *)p;
        size_t   count = n / sizeof(int16_t);
        const uint8_t vol = s_vol;

        /* The tap's before the volume, which it applies itself (audio_out.h). */
        const audio_out_tap_t tap = s_tap;
        const int64_t t_tap = esp_timer_get_time();
        if (tap) tap(smp, count / 2, vol);
        const int64_t tap_held = esp_timer_get_time() - t_tap;
        stall_note("the headset's tap", tap_held);
        if (tap_held > 60000 && s_hold_hook) s_hold_hook("tap", t_tap, tap_held, 0, 0);

        /* Volume in the playback path, never on the network path: that one
         * must stay allocation-free and as short as possible, because it
         * shares a socket with PTT. */
        if (vol != 100) {
            int32_t g = vol;
            for (size_t i = 0; i < count; i++)
                smp[i] = (int16_t)(((int32_t)smp[i] * g) / 100);
        }
        jack(smp, count / 2);
        if (s_dac_mute) memset(smp, 0, n);         /* the headset's alone */
        size_t written = 0;
        const uint32_t done0 = s_dma_done;
        s_dma_gap = 0;
        const int64_t t_i2s = esp_timer_get_time();
        i2s_channel_write(s_tx, smp, n, &written, portMAX_DELAY);
        const int64_t held = esp_timer_get_time() - t_i2s;
        stall_note("the jack's DMA", held);
        if (held > 60000 && s_hold_hook)
            s_hold_hook("jack", t_i2s, held, s_dma_done - done0, s_dma_gap);
        vRingbufferReturnItem(s_ring, p);
    }
}

esp_err_t audio_out_init(void)
{
    /* GPIO0 HIGH hands the PCM5100A to the ESP32-S3 rather than the secondary
     * ESP32. board_init() already does this; assert it here too because a
     * silent mux in the wrong position produces perfect logs and no sound. */
    gpio_set_level(BOARD_PIN_AUDIO_MUX_SEL, 1);

    s_ring = xRingbufferCreateWithCaps(RING_ALL, RINGBUF_TYPE_BYTEBUF,
                                       MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_ring, ESP_ERR_NO_MEM, TAG, "ring");
    s_sdr_ring = xRingbufferCreateWithCaps(SDR_RING_ALL, RINGBUF_TYPE_BYTEBUF,
                                           MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_sdr_ring, ESP_ERR_NO_MEM, TAG, "sdr ring");

        /* I2S1 explicitly, not AUTO: PDM receive for the microphone is only
     * available on I2S0 on the ESP32-S3, so the DAC must not take it. */
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    /* 4 x 180 frames = 2.9 kB of DMA memory, about half the default. Internal
     * RAM is the contended resource on this board; at 24 kHz this is still
     * 30 ms of buffering, comfortably more than the scheduler needs. */
    cc.dma_desc_num  = 4;
    cc.dma_frame_num = 180;
    /* Zero each DMA buffer once it has been played. Without this the DMA
     * keeps cycling through whatever it last held whenever the stream stops
     * -- a network stall, or the radio going quiet -- and the knob loops the
     * last 30 ms of audio until data returns. */
    cc.auto_clear    = true;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&cc, &s_tx, NULL), TAG, "chan");

    i2s_std_config_t sc = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                        I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,     /* PCM5100A derives its own clock */
            .bclk = BOARD_PIN_I2S_BCLK,
            .ws   = BOARD_PIN_I2S_WS,
            .dout = BOARD_PIN_I2S_DOUT,
            .din  = I2S_GPIO_UNUSED,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx, &sc), TAG, "std");
    const i2s_event_callbacks_t cbs = { .on_sent = on_dma_sent };
    i2s_channel_register_event_callback(s_tx, &cbs, NULL);
    ESP_RETURN_ON_ERROR(i2s_channel_enable(s_tx), TAG, "enable");

    s_stats.sample_rate = AUDIO_RATE_HZ;
    s_stats.channels    = AUDIO_CHANNELS;

    /* Core 1 with the rest of the "feel" work; priority above the UI so a
     * redraw cannot cause an audible gap, but below the knob. */
    xTaskCreatePinnedToCore(play_task, "audio", 3072, NULL, 11, NULL, 1);
    ESP_LOGI(TAG, "I2S up: %d Hz stereo, bclk=%d ws=%d dout=%d, %d kB PSRAM ring",
             AUDIO_RATE_HZ, BOARD_PIN_I2S_BCLK, BOARD_PIN_I2S_WS,
             BOARD_PIN_I2S_DOUT, RING_ALL / 1024);
    return ESP_OK;
}

bool audio_out_feed_pcm16(const int16_t *pcm, size_t frames, uint8_t channels)
{
    if (!s_ring || !pcm || !frames || (channels != 1 && channels != 2)) return false;
    s_stats.format      = TCI_AUDIO_FMT_INT16;
    s_stats.sample_rate = AUDIO_RATE_HZ;
    s_stats.channels    = channels;

    static int16_t tmp[512];                 /* the one network task feeds it */
    size_t done = 0;
    while (done < frames) {
        size_t chunk = frames - done;
        if (chunk > sizeof tmp / sizeof tmp[0] / 2) chunk = sizeof tmp / sizeof tmp[0] / 2;
        if (channels == 1) {
            for (size_t i = 0; i < chunk; i++)
                tmp[2 * i] = tmp[2 * i + 1] = pcm[done + i];
        } else {
            memcpy(tmp, pcm + 2 * done, chunk * 4);
        }
        if (xRingbufferSend(s_ring, tmp, chunk * 4, 0) != pdTRUE) {
            s_stats.dropped++;
            return false;
        }
        done += chunk;
    }
    s_stats.frames++;
    return true;
}

bool audio_out_feed(const void *frame, size_t len)
{
    if (!s_ring || len <= sizeof(tci_audio_hdr_t)) return false;

    const tci_audio_hdr_t *h = frame;
    if (h->type != TCI_AUDIO_TYPE_RX) return false;

    const uint8_t *payload = (const uint8_t *)frame + sizeof *h;
    size_t         avail   = len - sizeof *h;
    uint32_t       count   = h->length;          /* REAL samples, not frames */

    s_stats.format      = h->format;
    s_stats.sample_rate = h->sample_rate;
    s_stats.channels    = h->channels;

#if VFO_RADIO_THETISSDR || VFO_RADIO_OPENX6X00
    // Thetis and OpenX6X00 send individual samples. I2S and both Bluetooth paths consume L/R pairs.
    if (h->sample_rate != AUDIO_RATE_HZ || !count ||
        (h->channels != 1 && h->channels != 2) || count % h->channels ||
        count > avail / (h->format == TCI_AUDIO_FMT_INT16 ? 2 : 4)) return false;
    if (h->format == TCI_AUDIO_FMT_INT16)
        return audio_out_feed_pcm16((const int16_t *)payload, count / h->channels, h->channels);
#endif

    /* Convert into a bounded stack buffer, in chunks. int16 passes straight
     * through; float32 is scaled and saturated. */
    static int16_t tmp[512];
    size_t done = 0;

    while (done < count) {
        size_t chunk = count - done;
#if VFO_RADIO_THETISSDR || VFO_RADIO_OPENX6X00
        if (h->channels == 1 && chunk > sizeof tmp / sizeof tmp[0] / 2)
            chunk = sizeof tmp / sizeof tmp[0] / 2;
#endif
        if (chunk > sizeof tmp / sizeof tmp[0]) chunk = sizeof tmp / sizeof tmp[0];

        if (h->format == TCI_AUDIO_FMT_INT16) {
            if ((done + chunk) * 2 > avail) break;
            memcpy(tmp, payload + done * 2, chunk * 2);
        } else if (h->format == TCI_AUDIO_FMT_FLOAT32) {
            if ((done + chunk) * 4 > avail) break;
            const float *f = (const float *)(payload + done * 4);
            for (size_t i = 0; i < chunk; i++) {
                float v = f[i] * 32767.0f;
                if (v >  32767.0f) v =  32767.0f;
                if (v < -32768.0f) v = -32768.0f;
                tmp[i] = (int16_t)v;
            }
        } else {
            return false;                 /* int24/int32 not requested */
        }

#if VFO_RADIO_THETISSDR || VFO_RADIO_OPENX6X00
        if (h->channels == 1) {
            // Expand converted float samples backwards within the same scratch buffer.
            for (size_t i = chunk; i > 0; --i) {
                int16_t value = tmp[i - 1];
                tmp[2 * i - 2] = tmp[2 * i - 1] = value;
            }
        }
        size_t bytes = chunk * (h->channels == 1 ? 4 : 2);
#else
        size_t bytes = chunk * 2;
#endif
        /* Never block the WebSocket task. Dropping audio is always better than
         * stalling the socket that also carries PTT. */
        if (xRingbufferSend(s_ring, tmp, bytes, 0) != pdTRUE) {
            s_stats.dropped++;
            return false;
        }
        done += chunk;
    }
    s_stats.frames++;
    return true;
}
