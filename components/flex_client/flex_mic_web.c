/* The MIC profile note the configuration page keeps for the knob's own station
 * (GitHub #31), over HTTP. Registered by webcfg, behind its login
 * (radio_web_endpoints() in flex_client.c).
 *
 *   GET  /api/flexprofile   {"ok":true,"error":"","warn":"","mic":"Name"}:
 *                           the name kept; "" for none, the radio's default.
 *   POST /api/flexprofile   mic=<name>, form-encoded, and nothing beside it:
 *                           kept; empty, forgotten. A name no FlexRadio
 *                           profile could have, or any other field -- a
 *                           transmit or a global profile among them --
 *                           refused (400), and nothing changed.
 *
 * A note on the knob, and nothing more: the knob loads no profile, and says
 * nothing about one to the radio -- this file has no way to. FlexRadio's API,
 * as documented, shows nothing of a named MIC profile before it is loaded, VOX
 * included, and has no load that keeps VOX off, while a MIC profile with VOX
 * on lets sound, or DAX audio, key the transmitter by itself. Which MIC profile the knob's
 * station uses is the radio's: the one it has for that station.
 *
 * Everything here runs on the web server's one task: the name is read from
 * the settings at the first request, and changed only by a POST. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "flex_mic_web.h"
#include "flex_parse.h"
#include "kvstore.h"

static const char *TAG = "flexmic";

#define MIC_NS   "flex"                      /* flex_client.c's settings */
#define MIC_KEY  "micprof"
#define MIC_BODY 320                         /* a POST's body, at most */
#define SAID     "the knob sends the radio nothing about it"

static char s_mic[FLEX_PROF_NAME_MAX + 1];   /* the name kept; "" for none */
static bool s_read;

/* The name kept, read once the settings open: one no FlexRadio profile
 * could have -- a card written by hand, a name too long -- left out, and
 * said so. */
static void mic_read(void)
{
    if (s_read) return;
    kv_handle_t h;
    if (kv_open(MIC_NS, &h) != ESP_OK) return;   /* again at the next request */
    s_read = true;
    char v[sizeof s_mic];
    size_t n = sizeof v;
    const esp_err_t e = kv_get_str(h, MIC_KEY, v, &n);
    kv_close(h);
    if (e == ESP_OK && flex_prof_name_ok(v)) snprintf(s_mic, sizeof s_mic, "%s", v);
    else if (e != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "the MIC profile name in the settings is none a FlexRadio profile has: left out");
}

static esp_err_t mic_reply(httpd_req_t *r, const char *status, const char *error, const char *warn)
{
    char j[160 + 2 * sizeof s_mic];
    size_t n = (size_t)snprintf(j, sizeof j, "{\"ok\":%s,\"error\":\"%s\",\"warn\":\"%s\",\"mic\":\"",
                                error ? "false" : "true", error ? error : "", warn ? warn : "");
    for (const char *p = s_mic; *p && n + 4 < sizeof j; p++) {
        if (*p == '"' || *p == '\\') j[n++] = '\\';
        j[n++] = *p;
    }
    snprintf(j + n, sizeof j - n, "\"}");
    if (status) httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_sendstr(r, j);
}

static esp_err_t mic_get(httpd_req_t *r)
{
    mic_read();
    return mic_reply(r, NULL, NULL, NULL);
}

static esp_err_t mic_post(httpd_req_t *r)
{
    mic_read();
    char body[MIC_BODY];
    if (r->content_len >= sizeof body) return mic_reply(r, "400 Bad Request", "Too long", NULL);
    size_t got = 0;
    while (got < r->content_len) {
        const int k = httpd_req_recv(r, body + got, r->content_len - got);
        if (k <= 0) return ESP_FAIL;
        got += (size_t)k;
    }
    /* The bytes as received, before anything reads them: a NUL among them
     * would end every string read there, so the form would be taken up to
     * it while a field after it -- a transmit or a global profile among
     * them -- went unseen. */
    if (memchr(body, 0, got))
        return mic_reply(r, "400 Bad Request", "Not a form the knob reads: a NUL byte in it", NULL);
    body[got] = 0;
    if (!flex_form_only(body, "mic"))
        return mic_reply(r, "400 Bad Request", "The knob keeps a MIC profile name (mic=), and nothing else", NULL);
    char v[FLEX_PROF_NAME_MAX + 1];
    if (flex_form_field(body, "mic", v, sizeof v) != 1 || (v[0] && !flex_prof_name_ok(v)))
        return mic_reply(r, "400 Bad Request", "Not a name a FlexRadio profile can have", NULL);
    esp_err_t set = ESP_FAIL, wrote = ESP_FAIL;
    kv_handle_t h;
    if (kv_open(MIC_NS, &h) == ESP_OK) {
        kv_edit_begin(h);
        set = v[0] ? kv_set_str(h, MIC_KEY, v) : kv_erase_key(h, MIC_KEY);
        kv_edit_end(h);
        if (set == ESP_OK) wrote = kv_commit_wait(h, 3000);
        kv_close(h);
    }
    if (set != ESP_OK) {
        ESP_LOGW(TAG, "MIC profile note: not kept (0x%x)", (unsigned)set);
        return mic_reply(r, "500 Internal Server Error", "Not kept: the knob's settings did not take it", NULL);
    }
    snprintf(s_mic, sizeof s_mic, "%s", v);
    /* Written later (ESP_ERR_TIMEOUT) counts as written, as kvstore says.
     * The note's own text stays out of the log: a save or a clear is said
     * alone. */
    const bool card = wrote == ESP_OK || wrote == ESP_ERR_TIMEOUT;
    ESP_LOGI(TAG, "MIC profile note %s -- " SAID "%s", v[0] ? "saved" : "cleared (the radio's default)",
             card ? "" : " (not on the card)");
    return mic_reply(r, NULL, NULL, card ? NULL : "Kept until the knob restarts: the settings card did not take it");
}

size_t flex_mic_web_endpoints(const httpd_uri_t **out)
{
    static const httpd_uri_t uris[] = {
        { .uri = "/api/flexprofile", .method = HTTP_GET,  .handler = mic_get },
        { .uri = "/api/flexprofile", .method = HTTP_POST, .handler = mic_post },
    };
    *out = uris;
    return sizeof uris / sizeof uris[0];
}
