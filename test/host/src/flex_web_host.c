/* The multiflex firmware's configuration page on the PC, for its MIC profile
 * name (GitHub #31): components/webcfg as that firmware compiles it, on
 * shim/shim_httpd.c, with the knob's pages embedded as the firmware embeds
 * them, and components/flex_client's flex_mic_web.c behind the page's login
 * -- the firmware's radio_web_endpoints() gives webcfg those two endpoints
 * among its own, and webcfg registers each behind REQUIRE_AUTH. All but the
 * web SDR beside the radio (VFO_HAS_SDR), which is not this harness's.
 *
 * No radio: radio.h as a knob with no link has it, every call that would
 * change the radio said on stdout (@RADIO name) for flex_web.py to count --
 * none, whatever the page does with the MIC profile. The rest of the knob
 * is web_stubs.c's; the settings are the shim's NVS file, as kvstore keeps
 * them on a card.
 *
 *   flex_web_host NVSFILE web serve   the server on 127.0.0.1:SHIM_HTTP_PORT
 *                                     (@WEB), until stdin closes */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "flex_mic_web.h"
#include "net_prov.h"
#include "radio.h"
#include "shim.h"
#include "webcfg.h"

/* ------------------------------------------------- the radio: no link */

const char *radio_link_name(void) { return "LAN"; }
void radio_get_status(radio_status_t *out) { memset(out, 0, sizeof *out); }
bool radio_is_ready(void) { return false; }
bool radio_on_air(void) { return false; }
void radio_audio_suspend(bool suspend) { shim_say("@RADIO audio_suspend %d", suspend); }

/* What would change the radio: said, so a test can see none is called. */
#define SAID(name) { shim_say("@RADIO " #name); }
void radio_goto_freq(int64_t hz) SAID(goto_freq)
void radio_set_mode(const char *mode) SAID(set_mode)
void radio_set_filter(int32_t lo, int32_t hi) SAID(set_filter)
void radio_select_filter(uint8_t n) SAID(select_filter)
void radio_set_rit(int32_t hz) SAID(set_rit)
void radio_set_agc(const char *agc) SAID(set_agc)
void radio_set_gain(int8_t gain) SAID(set_gain)
void radio_select_rx(uint8_t rx) SAID(select_rx)
void radio_set_antenna(uint8_t ant, bool rx_ant) SAID(set_antenna)
void radio_set_tx_antenna(uint8_t ant) SAID(set_tx_antenna)
void radio_set_rf_gain(uint8_t pct) SAID(set_rf_gain)
void radio_set_rf_power(uint8_t pct) SAID(set_rf_power)
void radio_set_tuner(bool on) SAID(set_tuner)
void radio_set_squelch(uint8_t pct) SAID(set_squelch)
void radio_ptt_key(void) SAID(ptt_key)
void radio_ptt_unkey(void) SAID(ptt_unkey)
void radio_ptt_toggle(void) SAID(ptt_toggle)
#undef SAID

/* ------------------------------------------------- net_prov's radios */
/* The one entry a new knob has; a list saved, said (@RADIOS), not kept. */
int net_prov_radio_count(void) { return 1; }
int net_prov_radio_active(void) { return 0; }
bool net_prov_radio_get(int i, net_radio_t *out)
{
    if (i != 0) return false;
    memset(out, 0, sizeof *out);
    return true;
}
esp_err_t net_prov_radios_save(const net_radio_t *list, int n, int active)
{
    shim_say("@RADIOS saved %d", n);
    return ESP_OK;
}
esp_err_t net_prov_radio_activate(int i)
{
    shim_say("@RADIOS activate %d", i);
    return ESP_OK;
}

/* ------------------------------------------------- the page's endpoints */
/* The multiflex firmware's endpoints, as far as the page's MIC profile goes:
 * flex_client.c's radio_web_endpoints() adds SmartLink's and the found
 * radios' to these. */
size_t radio_web_endpoints(const httpd_uri_t **out);
size_t radio_web_endpoints(const httpd_uri_t **out) { return flex_mic_web_endpoints(out); }

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: flex_web_host NVSFILE web serve\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    setenv("SHIM_NVS", argv[1], 1);
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "web")) {
            if (webcfg_start() != ESP_OK) {
                fprintf(stderr, "flex_web_host: no web server\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "serve")) {
            char line[64];
            while (fgets(line, sizeof line, stdin)) {}
        } else {
            fprintf(stderr, "flex_web_host: %s?\n", argv[i]);
            return 2;
        }
    }
    shim_say("@QUIT");
    return 0;
}
