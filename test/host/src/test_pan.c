#include "tiny.h"
#include "aether_pan.h"
#include "k4_pan.h"
#include "icom_pan.h"
#include "flex_pan.h"

static uint8_t large[4096];
static uint8_t *reserve_pan(size_t n) { return n <= sizeof large ? large : NULL; }
static void receive_pan(void *ctx, const uint8_t *p, size_t n)
{
    CHECK(p == large && n == sizeof large);
    CHECK(k4_pan_decode(ctx, p, n));
}

static void test_aether(void)
{
    CASE("AetherSDR type 4, wide float32 row and frequency edges in words 8 and 9");
    enum { count = 12 * PAN_WIDTH };
    uint32_t header[16] = { 1, 0, 3, 0, 0, count, 4, 1, 14190000, 14210000 };
    uint8_t frame[64 + count * 4];
    memcpy(frame, header, 64);
    for (unsigned i = 0; i < count; ++i) {
        float dbm = i == count / 4 + 1 ? -45 : i == count / 2 ? -90 : -140;
        memcpy(frame + 64 + i * 4, &dbm, 4);
    }
    pan_samples_t row;
    pan_line_t line;
    CHECK(!aether_pan_decode(&row, frame, sizeof frame, 0, -135, -45));
    CHECK(!aether_pan_decode(&row, frame, sizeof frame - 1, 1, -135, -45));
    frame[6 * 4] = 1;
    CHECK(!aether_pan_decode(&row, frame, sizeof frame, 1, -135, -45));
    frame[6 * 4] = 4;
    CHECK(aether_pan_decode(&row, frame, sizeof frame, 1, -135, -45));
    CHECK_EQ(row.center, 14200000);
    CHECK_EQ(row.span, 20000);
    CHECK(pan_resample(&line, &row, row.center, -1, -135, -45));
    CHECK_EQ(line.level[76], 255);
    CHECK_EQ(line.level[75] + line.level[77], 0);
    CHECK_EQ(line.level[152], 128);
    CHECK(pan_resample(&line, &row, row.center, 5, -135, -45));
    CHECK_EQ(line.level[0], 255);
    float invalid = NAN;
    memcpy(frame + 64, &invalid, 4);
    CHECK(!aether_pan_decode(&row, frame, sizeof frame, 1, -135, -45));
}

static void test_pan(void)
{
    pan_samples_t row;
    pan_line_t line;
    CASE("Main K4 row, 14.200 MHz, 48 kHz tier, peak one quarter across");
    uint8_t k[27 + 608] = { 2, 1, 0, 0, 0, 0x60, 2, [11] = 0xc0, 0xac, 0xd8,
                            [19] = 48, [27 + 153] = 101 };
    CHECK(k4_pan_decode(&row, k, sizeof k));
    CHECK_EQ(row.center, 14200000);
    CHECK(pan_resample(&line, &row, row.center, -1, -135, -45));
    CHECK_EQ(line.span, 48000);
    CHECK_EQ(line.level[76], 255);
    CHECK_EQ(line.level[75] + line.level[77], 0);
    CHECK(!k4_pan_decode(&row, k, sizeof k - 1));
    k[4] = 1;
    CHECK(!k4_pan_decode(&row, k, sizeof k));

    CASE("K4 over the CAT/audio size limit, split across TCP reads");
    uint8_t wire[8 + sizeof large + 4] = { 0xfe, 0xfd, 0xfc, 0xfb, 0, 0, 16, 0 };
    k[4] = 0;
    k[5] = 0xe5;
    k[6] = 0x0f;
    memcpy(wire + 8, k, sizeof k);
    memcpy(wire + sizeof wire - 4, "\xfb\xfc\xfd\xfe", 4);
    k4_framer_t f;
    k4_framer_init(&f);
    f.pan_storage = reserve_pan;
    row.count = 0;
    k4_framer_push(&f, wire, 100, receive_pan, &row);
    CHECK_EQ(row.count, 0);
    k4_framer_push(&f, wire + 100, sizeof wire - 100, receive_pan, &row);
    CHECK_EQ(row.count, sizeof large - K4_PAN_HEADER);

    CASE("IC-705 LAN waveform, center plus half-span, cropped around the dial");
    uint8_t ci[15 + 475] = { 0, 1, 1, 0, 0, 0, 0x20, 0x14, 0, 0, 0, 1,
                             [15 + 237] = 160 };
    CHECK(icom_pan_decode(&row, ci, sizeof ci, 475, 0, false));
    CHECK_EQ(row.center, 14200000);
    CHECK_EQ(row.span, 20000);
    CHECK(pan_resample(&line, &row, row.center, 5, -135, -45));
    CHECK_EQ(line.span, 10000);
    CHECK_EQ(line.left, -5000);
    CHECK_EQ(line.level[152], 255);
    CHECK(!icom_pan_decode(&row, ci, sizeof ci, 0, 0, false));
    ci[14] = 1;
    CHECK(!icom_pan_decode(&row, ci, sizeof ci, 475, 0, false));

    CASE("IC-7300MK2 LAN 27 00 accepts 475 bins and rejects a 689-bin row");
    unsigned mk2_bins = scope_bins("IC-7300MK2");
    CHECK_EQ(mk2_bins, 475);
    CHECK_EQ(scope_bins("IC-7300"), 0);
    uint8_t mk2[15 + 689] = { 0, 1, 1, 0, 0, 0, 0x20, 0x14, 0, 0, 0, 1,
                              [15 + 119] = 160 };
    CHECK(icom_pan_decode(&row, mk2, 15 + 475, mk2_bins, 0, false));
    CHECK_EQ(row.count, 475);
    CHECK_EQ(row.bins[119], 160);
    CHECK(pan_resample(&line, &row, row.center, -1, -135, -45));
    CHECK_EQ(line.level[76], 255);
    CHECK_EQ(line.level[75] + line.level[77], 0);
    CHECK(!icom_pan_decode(&row, mk2, sizeof mk2, mk2_bins, 0, false));

    CASE("Dual receiver fixed scope, 14.1 to 14.3 MHz");
    uint8_t fixed[704] = { 1, 1, 1, 1, 0, 0, 0x10, 0x14, 0, 0, 0, 0x30, 0x14 };
    CHECK(!icom_pan_decode(&row, fixed, sizeof fixed, 689, 0, false));
    CHECK(icom_pan_decode(&row, fixed, sizeof fixed, 689, 1, false));
    CHECK_EQ(row.center, 14200000);
    CHECK_EQ(row.span, 200000);
    fixed[7] = 0xae;
    CHECK(!icom_pan_decode(&row, fixed, sizeof fixed, 689, 1, false));

    CASE("Flex FFT fragments out of order, duplicate, missing and inverted Y");
    flex_fft_t fft = {0};
    uint8_t data[12 + 608] = { 1, 0x30, 1, 0x30, 0, 2, 2, 0x60, 0, 0, 0, 7 };
    data[13 + 2 * 36] = 222;
    data[12 + 2 * 37] = 1;
    CHECK(!flex_fft_add(&fft, data, sizeof data));
    CHECK(!flex_fft_add(&fft, data, sizeof data));
    data[0] = data[1] = 0;
    CHECK(!flex_fft_add(&fft, data, sizeof data - 2));
    CHECK(flex_fft_add(&fft, data, sizeof data));
    CHECK_EQ(fft.bins[340], 33);
    CHECK_EQ(fft.bins[341], 0);
    CHECK_EQ(fft.bins[342], 255);
}

T_MAIN({ test_aether(); test_pan(); })
