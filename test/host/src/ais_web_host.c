/* AIS Radar's settings API on the PC: the firmware's own
 * components/ais_client/ais_web.c -- GET and POST /api/ais, as the
 * configuration page asks them -- and net_prov's net_ais.c behind it, on the
 * shim's store and HTTP server; the stream client stubbed. Driven by
 * test/host/ais_web.py.
 *
 *   ais_web_host STORE [legacy] serve
 *
 * legacy: the store first as v1.37.0 left it -- AISStream with a key of its
 * own (LEGACY_KEY), the radar's other settings beside it -- before the
 * settings are read, as at the first start of this firmware. Says @READY
 * once serving (on SHIM_HTTP_PORT), @SAVED n (the times the page's settings
 * were handed on) when stdin closes. Never a real token: the test's own. */
#include <stdio.h>
#include <string.h>

#include "esp_http_server.h"
#include "kvstore.h"
#include "net_ais.h"
#include "net_prov.h"
#include "shim.h"

#include "ais_client.h"

#define LEGACY_KEY "OLDKEY-c0ffee-legacy-web-0123456789abcdef"

static kv_handle_t s_h;
kv_handle_t net_prov_kv(void) { return s_h; }

/* The stream client, as ais_web.c asks it. */
static unsigned s_saved;
void ais_client_settings_saved(void) { s_saved++; }
void ais_client_feed(char *out, size_t n, bool *ok)
{
    snprintf(out, n, "connecting");
    *ok = false;
}
void ais_client_counts(uint32_t *per_min, int *known)
{
    *per_min = 0;
    *known = 0;
}
void ais_client_tables(const uint8_t **map, size_t *mn, const uint8_t **ports, size_t *pn)
{
    *map = NULL;
    *mn = 0;
    *ports = NULL;
    *pn = 0;
}

extern const httpd_uri_t ais_web_uris[];
extern const size_t      ais_web_uris_n;

int main(int argc, char **argv)
{
    const bool legacy = argc == 4 && !strcmp(argv[2], "legacy");
    if (!(argc == 3 || legacy) || strcmp(argv[argc - 1], "serve")) {
        fprintf(stderr, "usage: ais_web_host STORE [legacy] serve\n");
        return 2;
    }
    setenv("SHIM_NVS", argv[1], 1);
    if (kv_open("vfo", &s_h) != ESP_OK) return 2;
    if (legacy) {
        kv_set_u8(s_h, "aisrc", 0);
        kv_set_str(s_h, "aikey", LEGACY_KEY);
        kv_set_str(s_h, "aiplace", "Zeebrugge");
        kv_set_i32(s_h, "ailat", 51333000);
        kv_set_i32(s_h, "ailon", 3200000);
        kv_set_str(s_h, "aiurl", "http://192.168.1.20:8100");
        kv_set_str(s_h, "aiwatch", "205123000");
        kv_set_u8(s_h, "airng", 7);
        kv_commit_now(s_h);
    }
    net_ais_load(s_h);
    httpd_handle_t server;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&server, &cfg) != ESP_OK) return 2;
    for (size_t i = 0; i < ais_web_uris_n; i++) httpd_register_uri_handler(server, &ais_web_uris[i]);
    shim_say("@READY");
    char line[64];
    while (fgets(line, sizeof line, stdin)) {}
    shim_say("@SAVED %u", s_saved);
    return 0;
}
