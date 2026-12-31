#include "tiny.h"
#include "kv_img.h"
#include "spectrum_cfg.h"

static void check_profile(const kv_buf_t *card, const spectrum_cfg_t *expected)
{
    kv_rec_t r;
    CHECK(kv_buf_find(card, "thspec1", &r, NULL) && r.type == KV_T_BLOB &&
          r.vlen == sizeof *expected && !memcmp(r.val, expected, sizeof *expected));
}

static void test_profiles(void)
{
    CASE("Import existing NVS profiles and preserve later card edits");
    kv_buf_t card = { 0 }, base = { 0 }, flash = { 0 };
    kv_rules_t rules = { 0 };
    kv_merged_t result;
    spectrum_cfg_t cfg = { .v = { SP_COMBINED, 50, 30, 0, 0, -135, -45, 1, 1 } };
    for (int i = SP_BANDS; i < SP_COUNT; ++i) cfg.v[i] = -2;
    CHECK(spectrum_valid(&cfg));
    CHECK(kv_buf_set(&flash, KV_T_BLOB, "thspec1", &cfg, sizeof cfg) == 1);
    CHECK(kv_merge(&card, &base, &flash, &rules, &result) == 1);
    check_profile(&card, &cfg);
    CHECK(kv_base_of(&base, &flash) >= 0);
    cfg.v[SP_BANDS + 1] = 10;
    CHECK(kv_buf_set(&card, KV_T_BLOB, "thspec1", &cfg, sizeof cfg) == 1);
    CHECK(kv_merge(&card, &base, &flash, &rules, &result) == 0);
    check_profile(&card, &cfg);
    kv_buf_free(&card);
    kv_buf_free(&base);
    kv_buf_free(&flash);

    CASE("Band override, inherited span, automatic coverage and invalid values");
    CHECK(spectrum_span(&cfg, 3650000) == 10);
    CHECK(spectrum_span(&cfg, 7100000) == 50);
    CHECK(pan_view(3650000, 3650000, 353000, 10).width == 20000);
    CHECK(pan_view(3650000, 3650000, 353000, 0).width == 300000);
    CHECK(pan_view(28500000, 28500000, 353000, 0).width == 353000);
    cfg.v[SP_FPS] = 31;
    CHECK(!spectrum_valid(&cfg));
    cfg.v[SP_FPS] = 30;
    cfg.v[SP_BANDS] = -3;
    CHECK(!spectrum_valid(&cfg));
}

T_MAIN({ test_profiles(); })
