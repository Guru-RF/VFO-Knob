/* The configuration page of a firmware with no endpoints of its own to
 * test, on the PC: components/webcfg as that firmware compiles it, on
 * shim/shim_httpd.c, with the knob's pages embedded as the firmware embeds
 * them. Built three times (CMakeLists.txt), for the settings a page must
 * show on one firmware and not on another (cfg_web.py): as svxconnect
 * (VFO_RADIO_SVXCONNECT), as icom (VFO_RADIO_ICOM) and as icombt
 * (VFO_RADIO_ICOM and VFO_BT_RADIO, as the firmware's CMakeLists.txt has
 * it). All but the web SDR beside the Icom (VFO_HAS_SDR) and the reflector's
 * own endpoints (/api/svx: the page asks, and goes on without an answer).
 *
 * No radio: radio.h as a knob with no link has it. The rest of the knob is
 * web_stubs.c's; the settings are the shim's NVS file, as kvstore keeps
 * them on a card.
 *
 *   cfg_web_host NVSFILE web serve    the server on 127.0.0.1:SHIM_HTTP_PORT
 *                                     (@WEB), until stdin closes */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net_prov.h"
#include "radio.h"
#include "shim.h"
#include "webcfg.h"

/* ------------------------------------------------- the radio: no link */

#if VFO_BT_RADIO
const char *radio_link_name(void) { return "Bluetooth"; }
#else
const char *radio_link_name(void) { return "LAN"; }
#endif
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

#if VFO_BT_RADIO
/* The radio's link through the second chip (bt_link.h): no chip here, so
 * no radio found, none open. */
#include "bt_link.h"
bool bt_link_radio_can(void) { return false; }
void bt_link_radio_state(btl_radio_state_t *st, uint32_t *reports, uint8_t *conn)
{
    memset(st, 0, sizeof *st);
    *reports = 0;
    *conn = 0;
}
void bt_link_radio_stats(uint32_t *resends, uint32_t *gaps, uint32_t *dups) { *resends = *gaps = *dups = 0; }
#endif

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

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: cfg_web_host NVSFILE web serve\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    setenv("SHIM_NVS", argv[1], 1);
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "web")) {
            if (webcfg_start() != ESP_OK) {
                fprintf(stderr, "cfg_web_host: no web server\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "serve")) {
            char line[64];
            while (fgets(line, sizeof line, stdin)) {}
        } else {
            fprintf(stderr, "cfg_web_host: %s?\n", argv[i]);
            return 2;
        }
    }
    shim_say("@QUIT");
    return 0;
}
