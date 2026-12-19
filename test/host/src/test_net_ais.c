/* AIS Radar's settings (components/net_prov/net_ais.c) on the shim's store,
 * as a start reads them and the page saves them: an Open Waters token kept
 * whole under its own key, 1023 characters and not one more, never cut;
 * an AISStream.io key the firmware before kept dropped at the first start,
 * off every copy (a scrub), and never read -- whatever else is set, the
 * source's number unchanged, a restart, a downgrade and back -- while
 * everything else the radar kept stays as it was, its own AIS-catcher above
 * all. Nothing here may print a token or a key: the test's output is
 * searched for them (CMakeLists.txt). Tokens, keys and places are made up. */
#include "tiny.h"

#include <unistd.h>

#include "ais.h"
#include "kvstore.h"
#include "net_ais.h"
#include "net_prov.h"

extern uint32_t shim_kv_scrubs;

static kv_handle_t s_h;
kv_handle_t net_prov_kv(void) { return s_h; }

#define OLD_KEY "OLDKEY-c0ffee-legacy-0123456789abcdef"     /* an AISStream key, as v1.37.0 kept it */

static const char *const KEYS[] = { "ailat", "ailon", "aiplace", "aikey", "aitoken", "aiurl", "aiwatch",
                                    "aisrc", "aiunit", "airng", "aishow", "aiopt", "airefr" };

static void forget_all(void)
{
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) kv_erase_key(s_h, KEYS[i]);
}

static bool stored(const char *key)
{
    size_t n = 0;
    return kv_get_str(s_h, key, NULL, &n) == ESP_OK;
}

/* A token of n characters, "ak1.TOKEN-SECRET-" and then every character a
 * token may have, in turn. */
static void token(char *k, size_t n)
{
    static const char HEAD[] = "ak1.TOKEN-SECRET-";
    size_t j = 0;
    for (; j < n && HEAD[j]; j++) k[j] = HEAD[j];
    for (unsigned c = 0x21; j < n; c = c >= 0x7E ? 0x21 : c + 1)
        if (c != '"' && c != '\\') k[j++] = (char)c;
    k[n] = 0;
}

/* What v1.37.0 left: AISStream with a key, or its own AIS-catcher. */
static void old_firmware(uint8_t src)
{
    kv_set_i32(s_h, "ailat", 51230000);
    kv_set_i32(s_h, "ailon", 2910000);
    kv_set_str(s_h, "aiplace", "Oostende");
    kv_set_str(s_h, "aikey", OLD_KEY);
    kv_set_str(s_h, "aiurl", "http://192.0.2.10:8100");
    kv_set_str(s_h, "aiwatch", "205123000, NORDIC");
    kv_set_u8(s_h, "aisrc", src);
    kv_set_u8(s_h, "aiunit", 1);
    kv_set_u8(s_h, "airng", 3);
    kv_set_u8(s_h, "aishow", 2);
    kv_set_u8(s_h, "aiopt", 5);
    kv_set_u8(s_h, "airefr", 9);
    kv_commit(s_h);
}

static void kept_as_it_was(const net_ais_t *a, uint8_t src)
{
    CHECK_EQ(a->lat_e6, 51230000);
    CHECK_EQ(a->lon_e6, 2910000);
    CHECK_STR(a->place, "Oostende");
    CHECK_STR(a->url, "http://192.0.2.10:8100");
    CHECK_STR(a->watch, "205123000, NORDIC");
    CHECK_EQ(a->source, src);
    CHECK_EQ(a->units, 1);
    CHECK_EQ(a->range, 3);
    CHECK_EQ(a->show, 2);
    CHECK_EQ(a->opts, 5);
    CHECK_EQ(a->refresh_s, 9);
}

static void test_upgrade(void)
{
    static char k[NET_AIS_KEY_MAX + 1];
    net_ais_t a;

    CASE("from v1.37.0 with an AISStream key: dropped at the first start, off every copy, never in its place");
    forget_all();
    old_firmware(AIS_SRC_OPENWATERS);
    CHECK_EQ(net_prov_ais_key(k, sizeof k), 0);              /* asked before the start read anything */
    const uint32_t s0 = shim_kv_scrubs;
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);
    CHECK_EQ(net_prov_ais_key(k, sizeof k), 0);
    CHECK_STR(k, "");
    CHECK(!stored("aikey"));
    CHECK(!stored("aitoken"));
    CHECK_EQ(shim_kv_scrubs, s0 + 1);
    kept_as_it_was(&a, AIS_SRC_OPENWATERS);

    CASE("...and the next start: nothing more to drop, nothing scrubbed again, still no token");
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);
    CHECK_EQ(net_prov_ais_key(k, sizeof k), 0);
    CHECK_EQ(shim_kv_scrubs, s0 + 1);
    kept_as_it_was(&a, AIS_SRC_OPENWATERS);

    CASE("from v1.37.0 with its own AIS-catcher and a key besides: the key dropped, the catcher kept");
    forget_all();
    old_firmware(AIS_SRC_CATCHER);
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);
    CHECK(!stored("aikey"));
    CHECK_EQ(shim_kv_scrubs, s0 + 2);
    kept_as_it_was(&a, AIS_SRC_CATCHER);

    CASE("nothing kept at all: Westende, Open Waters, no token, nothing scrubbed");
    forget_all();
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK_EQ(a.lat_e6, NET_AIS_HOME_LAT_E6);
    CHECK_EQ(a.lon_e6, NET_AIS_HOME_LON_E6);
    CHECK_STR(a.place, NET_AIS_HOME);
    CHECK_EQ(a.source, AIS_SRC_OPENWATERS);
    CHECK(!a.key);
    CHECK_EQ(shim_kv_scrubs, s0 + 2);
}

static void test_token(void)
{
    static char k[NET_AIS_KEY_MAX + 2], back[NET_AIS_KEY_MAX + 2];
    net_ais_t a;

    CASE("a token of 1023 characters: kept whole, under its own key, and whole after a restart");
    forget_all();
    old_firmware(AIS_SRC_OPENWATERS);
    net_ais_load(s_h);
    net_prov_ais(&a);
    const uint32_t g0 = a.key_gen, s0 = shim_kv_scrubs;
    token(k, NET_AIS_KEY_MAX);
    CHECK_EQ(net_prov_save_ais_key(k), ESP_OK);
    net_prov_ais(&a);
    CHECK(a.key);
    CHECK(a.key_gen != g0);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), NET_AIS_KEY_MAX);
    CHECK(!strcmp(back, k));
    size_t n = sizeof back;
    CHECK(kv_get_str(s_h, "aitoken", back, &n) == ESP_OK && n == NET_AIS_KEY_MAX + 1 && !strcmp(back, k));
    CHECK(!stored("aikey"));
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(a.key);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), NET_AIS_KEY_MAX);
    CHECK(!strcmp(back, k));
    kept_as_it_was(&a, AIS_SRC_OPENWATERS);
    CHECK_EQ(shim_kv_scrubs, s0);

    CASE("asked into too small a buffer: nothing, not a token cut short");
    memset(back, 'x', sizeof back);
    CHECK_EQ(net_prov_ais_key(back, NET_AIS_KEY_MAX), 0);
    CHECK_STR(back, "");
    CHECK_EQ(net_prov_ais_key(NULL, 0), 0);

    CASE("1024 characters, a space, a quote, a backslash: refused, the token kept as it was");
    net_prov_ais(&a);
    const uint32_t g1 = a.key_gen;
    static char longer[NET_AIS_KEY_MAX + 2];
    token(longer, NET_AIS_KEY_MAX + 1);
    CHECK_EQ(net_prov_save_ais_key(longer), ESP_ERR_INVALID_ARG);
    CHECK_EQ(net_prov_save_ais_key("ak1.a b"), ESP_ERR_INVALID_ARG);
    CHECK_EQ(net_prov_save_ais_key("ak1.a\"b"), ESP_ERR_INVALID_ARG);
    CHECK_EQ(net_prov_save_ais_key("ak1.a\\b"), ESP_ERR_INVALID_ARG);
    net_prov_ais(&a);
    CHECK_EQ(a.key_gen, g1);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), NET_AIS_KEY_MAX);
    CHECK(!strcmp(back, k));

    CASE("the same token again: nothing written, no new connection");
    CHECK_EQ(net_prov_save_ais_key(k), ESP_OK);
    net_prov_ais(&a);
    CHECK_EQ(a.key_gen, g1);

    CASE("the page's settings saved: the token neither set nor cleared by them, the old key never written");
    net_ais_t b = a;
    b.key = false;
    b.key_gen = g1 + 7;
    b.range = 4;
    net_prov_save_ais(&b);
    net_prov_ais(&a);
    CHECK(a.key);
    CHECK_EQ(a.key_gen, g1);
    CHECK_EQ(a.range, 4);
    CHECK(stored("aitoken"));
    CHECK(!stored("aikey"));

    CASE("a downgrade and back: v1.37.0's key typed again dropped, the token kept");
    kv_set_str(s_h, "aikey", OLD_KEY);
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(a.key);
    CHECK(!stored("aikey"));
    CHECK_EQ(shim_kv_scrubs, s0 + 1);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), NET_AIS_KEY_MAX);
    CHECK(!strcmp(back, k));

    CASE("forgotten: off the store and every copy, no token, a new connection");
    net_prov_ais(&a);
    const uint32_t g2 = a.key_gen;
    CHECK_EQ(net_prov_save_ais_key(NULL), ESP_OK);
    net_prov_ais(&a);
    CHECK(!a.key);
    CHECK(a.key_gen != g2);
    CHECK(!stored("aitoken"));
    CHECK_EQ(shim_kv_scrubs, s0 + 2);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), 0);
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);

    CASE("a token on the card no token can be -- too long, or with a quote: none, never cut to fit");
    token(longer, NET_AIS_KEY_MAX + 1);
    kv_set_str(s_h, "aitoken", longer);
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), 0);
    kv_set_str(s_h, "aitoken", "ak1.a\"b");
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(!a.key);
    kv_set_str(s_h, "aitoken", "ak1.TOKEN-SECRET-short");
    net_ais_load(s_h);
    net_prov_ais(&a);
    CHECK(a.key);
    CHECK_EQ(net_prov_ais_key(back, sizeof back), 22);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: test_net_ais STORE-FILE\n");
        return 2;
    }
    unlink(argv[1]);
    setenv("SHIM_NVS", argv[1], 1);
    kv_open("vfo", &s_h);
    test_upgrade();
    test_token();
    unlink(argv[1]);
    printf("%s: %d checks, %d failed\n", __FILE__, t_run, t_fail);
    return t_fail ? 1 : 0;
}
