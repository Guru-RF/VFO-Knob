/* AIS Radar's settings (VFO_RADIO=ais): net_prov's part for the radar --
 * its middle, its source, its own AIS-catcher, the dial's range and what it
 * shows -- and Open Waters' token. See net_prov.h.
 *
 * Each its own key in the settings' namespace, so a page that changes one
 * writes one. The token is "aitoken": up to 1023 characters, kept whole or
 * not at all; in RAM in PSRAM beside the rest, under the same lock, and
 * handed out only whole. Never logged.
 *
 * AISStream.io closes at the end of 2026, and its key -- "aikey", kept by
 * v1.37.0 and before -- is no Open Waters token. One still kept is erased
 * at the start and scrubbed off every copy, NVS's frozen one too, without
 * ever being read: so it is sent nowhere, whatever the source's number says
 * (0, AISStream's then, is Open Waters' now). An older firmware put back
 * finds no key; one typed into it is dropped again at this one's next start.
 *
 * Built on the PC too, on the shim's store (test/host test_net_ais). */
#include "net_ais.h"
#include "net_prov.h"

#include <stdlib.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#if VFO_RADIO_AIS
#include "adsb.h"
#include "ais.h"

_Static_assert(NET_AIS_KEY_MAX == AIS_KEY_MAX, "net_prov.h's NET_AIS_KEY_MAX is ais.h's AIS_KEY_MAX");

static const char *TAG = "net_ais";

#define KEY_TOKEN "aitoken"
#define KEY_OLD   "aikey"           /* AISStream.io's key, v1.37.0 and before: dropped, never read */

/* AIS Radar's radar, and the token: in PSRAM, as ADS-B Radar's. */
EXT_RAM_BSS_ATTR static net_ais_t s_ais;
EXT_RAM_BSS_ATTR static char      s_key[NET_AIS_KEY_MAX + 1];
static portMUX_TYPE s_ais_lock = portMUX_INITIALIZER_UNLOCKED;

/* Gone for good before a free: a plain memset there may be left out. */
static void wipe(void *p, size_t n)
{
    volatile char *v = p;
    while (n--) *v++ = 0;
}

/* Whether a key is there, of any kind, without reading what it holds. */
static bool kept(kv_handle_t h, const char *key)
{
    size_t n = 0;
    return kv_get_str(h, key, NULL, &n) == ESP_OK || kv_get_blob(h, key, NULL, &n) == ESP_OK;
}

void net_ais_load(kv_handle_t h)
{
    net_ais_t a = {
        .lat_e6 = NET_AIS_HOME_LAT_E6, .lon_e6 = NET_AIS_HOME_LON_E6, .place = NET_AIS_HOME,
        .source = AIS_SRC_OPENWATERS, .range = 5, .opts = NET_AIS_OPTS_DEFAULT, .refresh_s = 5,
    };
    int32_t la, lo;
    if (kv_get_i32(h, "ailat", &la) == ESP_OK && kv_get_i32(h, "ailon", &lo) == ESP_OK &&
        la >= -90000000 && la <= 90000000 && lo >= -180000000 && lo <= 180000000) {
        a.lat_e6 = la;
        a.lon_e6 = lo;
    }
    size_t len = sizeof a.place;  kv_get_str(h, "aiplace", a.place, &len);
    len = sizeof a.url;           kv_get_str(h, "aiurl", a.url, &len);
    len = sizeof a.watch;         kv_get_str(h, "aiwatch", a.watch, &len);
    uint8_t v;
    if (kv_get_u8(h, "aisrc", &v) == ESP_OK && ais_src_ok(v))       a.source = v;
    if (kv_get_u8(h, "aiunit", &v) == ESP_OK && adsb_units_ok(v))   a.units = v;
    if (kv_get_u8(h, "airng", &v) == ESP_OK && v < AIS_RANGES)      a.range = v;
    if (kv_get_u8(h, "aishow", &v) == ESP_OK && ais_show_ok(v))     a.show = v;
    if (kv_get_u8(h, "aiopt", &v) == ESP_OK && v < 8)               a.opts = v;
    if (kv_get_u8(h, "airefr", &v) == ESP_OK && v >= NET_AIS_REFRESH_MIN && v <= NET_AIS_REFRESH_MAX)
        a.refresh_s = v;

    /* AISStream's key: gone, off every copy, unread. */
    if (kept(h, KEY_OLD)) {
        kv_erase_key(h, KEY_OLD);
        kv_scrub_wait(h, 3000);
        ESP_LOGW(TAG, "the AISStream.io key kept before is dropped: AISStream.io closes at the end of 2026, "
                      "and Open Waters asks a token of its own -- set it on the configuration page");
    }

    /* The token: whole, and one a token can be, or none. */
    size_t kn = 0;
    char *k = kv_dup(h, KEY_TOKEN, &kn);
    const bool ok = k && kn <= NET_AIS_KEY_MAX && strlen(k) == kn && ais_key_ok(k);
    if (k && !ok) ESP_LOGW(TAG, "the token kept is none Open Waters gives: set it again on the configuration page");

    portENTER_CRITICAL(&s_ais_lock);
    a.key = ok;
    a.key_gen = s_ais.key_gen + 1;
    s_ais = a;
    memset(s_key, 0, sizeof s_key);
    if (ok) memcpy(s_key, k, kn + 1);
    portEXIT_CRITICAL(&s_ais_lock);
    if (k) {
        wipe(k, kn);
        free(k);
    }
}

void net_prov_ais(net_ais_t *out)
{
    portENTER_CRITICAL(&s_ais_lock);
    *out = s_ais;
    portEXIT_CRITICAL(&s_ais_lock);
}

void net_prov_save_ais(const net_ais_t *in)
{
    net_ais_t was, a = *in;
    net_prov_ais(&was);
    const bool pos = a.lat_e6 >= -90000000 && a.lat_e6 <= 90000000 &&
                     a.lon_e6 >= -180000000 && a.lon_e6 <= 180000000;
    if (!pos) { a.lat_e6 = was.lat_e6; a.lon_e6 = was.lon_e6; memcpy(a.place, was.place, sizeof a.place); }
    if (!ais_src_ok(a.source))    a.source = was.source;
    if (!adsb_units_ok(a.units))  a.units = was.units;
    if (a.range >= AIS_RANGES)    a.range = was.range;
    if (!ais_show_ok(a.show))     a.show = was.show;
    if (a.opts >= 8)              a.opts = was.opts;
    if (a.refresh_s < NET_AIS_REFRESH_MIN || a.refresh_s > NET_AIS_REFRESH_MAX) a.refresh_s = was.refresh_s;
    a.place[sizeof a.place - 1] = 0;
    a.url[sizeof a.url - 1] = 0;
    a.watch[sizeof a.watch - 1] = 0;
    a.key = was.key;                     /* the token's own calls' */
    a.key_gen = was.key_gen;
    if (!memcmp(&a, &was, sizeof a)) return;
    portENTER_CRITICAL(&s_ais_lock);
    a.key = s_ais.key;                   /* ...even one saved meanwhile */
    a.key_gen = s_ais.key_gen;
    s_ais = a;
    portEXIT_CRITICAL(&s_ais_lock);

    kv_handle_t h = net_prov_kv();
    if (a.lat_e6 != was.lat_e6 || a.lon_e6 != was.lon_e6) {
        kv_set_i32(h, "ailat", a.lat_e6);
        kv_set_i32(h, "ailon", a.lon_e6);
    }
    if (strcmp(a.place, was.place))   kv_set_str(h, "aiplace", a.place);
    if (strcmp(a.url, was.url))       kv_set_str(h, "aiurl", a.url);
    if (strcmp(a.watch, was.watch))   kv_set_str(h, "aiwatch", a.watch);
    if (a.source != was.source)       kv_set_u8(h, "aisrc", a.source);
    if (a.units != was.units)         kv_set_u8(h, "aiunit", a.units);
    if (a.range != was.range)         kv_set_u8(h, "airng", a.range);
    if (a.show != was.show)           kv_set_u8(h, "aishow", a.show);
    if (a.opts != was.opts)           kv_set_u8(h, "aiopt", a.opts);
    if (a.refresh_s != was.refresh_s) kv_set_u8(h, "airefr", a.refresh_s);
    kv_commit_now(h);
}

size_t net_prov_ais_key(char *out, size_t n)
{
    if (!out || !n) return 0;
    portENTER_CRITICAL(&s_ais_lock);
    const size_t len = strnlen(s_key, sizeof s_key);
    const bool fits = len < n;
    if (fits) memcpy(out, s_key, len + 1);
    else      out[0] = 0;
    portEXIT_CRITICAL(&s_ais_lock);
    return fits ? len : 0;
}

esp_err_t net_prov_save_ais_key(const char *key)
{
    const bool forget = !key || !*key;
    if (!forget && !ais_key_ok(key)) return ESP_ERR_INVALID_ARG;
    portENTER_CRITICAL(&s_ais_lock);
    const bool same = forget ? !s_key[0] : !strcmp(s_key, key);
    portEXIT_CRITICAL(&s_ais_lock);
    if (same) return ESP_OK;
    kv_handle_t h = net_prov_kv();
    const esp_err_t e = forget ? kv_erase_key(h, KEY_TOKEN) : kv_set_str(h, KEY_TOKEN, key);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "the token is not kept: %s", esp_err_to_name(e));
        return e == ESP_ERR_INVALID_ARG ? ESP_ERR_INVALID_STATE : e;     /* no store: not the token's fault */
    }
    const size_t n = forget ? 0 : strlen(key);
    portENTER_CRITICAL(&s_ais_lock);
    memset(s_key, 0, sizeof s_key);
    if (!forget) memcpy(s_key, key, n + 1);
    s_ais.key = !forget;
    s_ais.key_gen++;
    portEXIT_CRITICAL(&s_ais_lock);
    if (forget) {
        kv_scrub_wait(h, 5000);              /* off every copy, NVS's too */
        ESP_LOGI(TAG, "the token is forgotten");
    } else {
        kv_commit_now(h);
        ESP_LOGI(TAG, "a new token is kept");
    }
    return ESP_OK;
}
#endif /* VFO_RADIO_AIS */
