/* What webcfg.c asks of the rest of the knob, for owrx_web_host (and
 * wsdr_web_host, flex_web_host): the parts
 * the configuration and radio pages only read or pass on -- OTA, the
 * Bluetooth chip, the face, the board, WiFi, the knob's own settings -- as
 * a new knob has them, doing nothing. The receivers' list and the receiver
 * itself are the real ones (owrx_host.c, components/owrx_client). The page's
 * login is the shipped admin/admin. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_in.h"
#include "audio_out.h"
#include "board.h"
#include "bt_level.h"
#include "bt_link.h"
#include "esp_app_desc.h"
#include "esp_core_dump.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "freertos/task.h"
#include "net_prov.h"
#include "netlog.h"
#include "ota.h"
#include "shim.h"
#include "ui.h"
#include "vfo_tune.h"

/* ------------------------------------------------------------ the log */

/* No ring on the PC: a report's log is this one line. */
size_t netlog_copy(char *out, size_t cap)
{
    return (size_t)snprintf(out, cap, "I (1) vfo: the host's log\n");
}

/* ------------------------------------------------- the knob's settings */

static vfo_cfg_t s_cfg = { .radio_port = 8073 };
static uint8_t   s_vol = 60;

const vfo_cfg_t *net_prov_cfg(void) { return &s_cfg; }
esp_err_t net_prov_save_cfg(const vfo_cfg_t *cfg) { s_cfg = *cfg; return ESP_OK; }
bool net_prov_ap_active(void) { return false; }
static net_screen_t s_screen = { NET_SAVER_MATRIX, 1, 1, 1 };
void net_prov_screen(net_screen_t *out) { *out = s_screen; }
void net_prov_save_screen(const net_screen_t *s) { s_screen = *s; }
static char s_tz[NET_TZ_NAME_LEN] = "Europe/Brussels";
static bool s_h24 = true;
const char *net_prov_tz_name(void) { return s_tz; }
const char *net_prov_tz_rule(void) { return "CET-1CEST,M3.5.0,M10.5.0/3"; }
bool net_prov_clock24(void) { return s_h24; }
void net_prov_save_time(const char *name, const char *rule, bool h24)
{
    if (name && rule) snprintf(s_tz, sizeof s_tz, "%s", name);
    s_h24 = h24;
}
static uint8_t s_ck_face;
static bool s_ck_sec = true;
uint8_t net_prov_clock_face(void) { return s_ck_face; }
bool net_prov_clock_seconds(void) { return s_ck_sec; }
void net_prov_save_clock(uint8_t face, bool seconds) { s_ck_face = face; s_ck_sec = seconds; }
void wallclock_set_zone(const char *rule) { (void)rule; }
uint8_t net_prov_boot_count(void) { return 0; }
void net_prov_boot_ok(void) {}
uint8_t net_prov_volume(void) { return s_vol; }
uint8_t net_prov_mic_gain(void) { return 100; }
uint8_t net_prov_mic_gain_headset(void) { return 100; }
uint16_t net_prov_ota_hours(void) { return 0; }
void net_prov_save_audio(uint8_t volume, uint8_t mic, uint8_t mic_hs) { s_vol = volume; (void)mic; (void)mic_hs; }
void net_prov_save_ota_hours(uint16_t hours) { (void)hours; }
static uint8_t s_bright = 80, s_jack_db;
uint8_t net_prov_brightness(void) { return s_bright; }
void net_prov_save_brightness(uint8_t percent) { s_bright = percent; }
uint8_t net_prov_jack_db(void) { return s_jack_db; }
void net_prov_save_jack_db(uint8_t db) { if (db <= 12 && db % 3 == 0) s_jack_db = db; }
static uint8_t s_tx_mic;
uint8_t net_prov_tx_mic(void) { return s_tx_mic; }
void net_prov_save_tx_mic(uint8_t src) { if (src <= 1) s_tx_mic = src; }
static uint8_t s_sat_track;
uint8_t net_prov_sat_track(void) { return s_sat_track; }
/* Each call said (@SATTRK, @CHSTEP below), for a test of the firmwares whose
 * API must not reach them (cfg_web.py). */
void net_prov_save_sat_track(uint8_t track)
{
    shim_say("@SATTRK %u", (unsigned)track);
    if (track <= 2) s_sat_track = track;
}
static int32_t s_chan_step;
int32_t net_prov_chan_step(void) { return s_chan_step; }
void net_prov_save_chan_step(int32_t hz)
{
    shim_say("@CHSTEP %ld", (long)hz);
    if (hz == 0 || tune_chan_valid(hz)) s_chan_step = hz;
}
static bool s_lock_ptt;
bool net_prov_lock_ptt(void) { return s_lock_ptt; }
void net_prov_save_lock_ptt(bool keys) { s_lock_ptt = keys; }
static bool s_ptt_hold;
bool net_prov_ptt_hold(void) { return s_ptt_hold; }
void net_prov_save_ptt_hold(bool hold) { s_ptt_hold = hold; }
static bool s_turned;
bool net_prov_turned(void) { return s_turned; }
void net_prov_save_turned(bool turned) { s_turned = turned; }
static int8_t s_trim;
int8_t net_prov_trim(void) { return s_trim; }
void net_prov_save_trim(int8_t degrees) { s_trim = degrees; }
uint8_t net_prov_beam_dirs(void) { return 4; }
/* The page's login as a knob keeps it: shipped admin/admin, so the page asks
 * for a password of the owner's own first, as on the WiFi. */
static char s_web_user[24] = "admin", s_web_pass[33] = "admin";
void net_prov_save_web(const char *user, const char *pass)
{
    if (user && *user) snprintf(s_web_user, sizeof s_web_user, "%s", user);
    if (pass && *pass) snprintf(s_web_pass, sizeof s_web_pass, "%s", pass);
}
bool net_prov_web_is_default(void) { return strcmp(s_web_pass, "admin") == 0; }
const char *net_prov_web_user(void) { return s_web_user; }
const char *net_prov_web_pass(void) { return s_web_pass; }
int net_prov_scan(net_prov_net_t *out, int max) { (void)out; (void)max; return 0; }
esp_err_t net_prov_join(const char *ssid, const char *pass) { (void)ssid; (void)pass; return ESP_FAIL; }
net_join_t net_prov_join_state(char *ssid, size_t sn, char *why, size_t wn)
{
    if (sn) ssid[0] = 0;
    if (wn) why[0] = 0;
    return NET_JOIN_IDLE;
}
int net_prov_wifi_count(void) { return 0; }
bool net_prov_wifi_get(int i, net_wifi_t *out) { (void)i; (void)out; return false; }
const char *net_prov_wifi_now(void) { return ""; }
esp_err_t net_prov_wifis_save(const net_wifi_t *list, int n) { (void)list; (void)n; return ESP_OK; }
bool net_prov_peek(const char *key) { (void)key; return false; }
bool net_prov_take_once(const char *key) { (void)key; return false; }

/* ------------------------------------------------- OTA: none here */

/* As on the knob, the channel is the suffix of the project name. */
const char *ota_radio(void) { return esp_app_get_description()->project_name + strlen("vfo-knob-"); }
const char *ota_root_url(void) { return ""; }
const char *ota_base_url(void) { return ""; }
bool ota_busy(void) { return false; }
void ota_get_status(ota_status_t *out) { memset(out, 0, sizeof *out); }
bool ota_is_newer(const char *a, const char *b) { (void)a; (void)b; return false; }
void ota_mark_valid(void) {}
esp_err_t ota_set_interval(uint32_t hours) { (void)hours; return ESP_OK; }
esp_err_t ota_start_check(bool install) { (void)install; return ESP_ERR_INVALID_STATE; }
esp_err_t ota_upload_begin(const char *radio, size_t size) { (void)radio; (void)size; return ESP_ERR_NOT_SUPPORTED; }
esp_err_t ota_upload_write(const void *d, size_t n) { (void)d; (void)n; return ESP_FAIL; }
esp_err_t ota_upload_end(void) { return ESP_FAIL; }
void ota_upload_abort(void) {}
void ota_watchdog_relax(bool relaxed) { (void)relaxed; }
bool ota_companion_image_ok(const uint8_t *img, size_t n, char *ver, size_t cap, uint8_t sha[8])
{
    (void)img; (void)n; (void)ver; (void)cap; (void)sha;
    return false;
}
void ota_companion_offer(ota_comp_offer_t *out) { memset(out, 0, sizeof *out); }

/* ------------------------------------------------- no second chip */

/* ...unless a page test asks for one (bt_web.py): with VFO_STUB_BT_NAME, a
 * second chip that answers, a headset of that name connected to it, at a
 * made-up, locally administered address; with VFO_STUB_BT_OLD=1 too, that
 * chip's firmware from before a speaker-mic's PTT keys. A speaker-mic's
 * choice is kept here, as bt_link.c keeps it, until the host stops. */
static const uint8_t stub_hs_bda[6] = { 0x02, 0x00, 0x00, 0x00, 0x54, 0x01 };
static bt_link_ptt_keys_t stub_pk;

static bool stub_chip(void) { return getenv("VFO_STUB_BT_NAME") != NULL; }
static bool stub_chip_old(void) { return stub_chip() && getenv("VFO_STUB_BT_OLD") != NULL; }

int bt_level_default(uint8_t kind) { (void)kind; return 0; }
bool bt_level_ok(long db) { (void)db; return false; }
int bt_link_battery(void) { return -1; }
bool bt_link_boom_ptt(void) { return false; }
void bt_link_connect(const uint8_t bda[6]) { (void)bda; }
void bt_link_disconnect(void) {}
void bt_link_forget(const uint8_t bda[6]) { (void)bda; }
int bt_link_found(btl_found_t *out, int max) { (void)out; (void)max; return 0; }
bool bt_link_headset_connected(void) { return false; }
int bt_link_known(bt_known_rec_t *out, int max) { (void)out; (void)max; return 0; }
int bt_link_level(const uint8_t bda[6], uint8_t kind, bool *own) { (void)bda; (void)kind; if (own) *own = false; return 0; }
void bt_link_scan(uint8_t seconds) { (void)seconds; }
void bt_link_set_boom_ptt(bool on) { (void)on; }
void bt_link_ptt_keys(bt_link_ptt_keys_t *out)
{
    *out          = stub_pk;
    out->firmware = BT_LINK_PTT_KEYS;
    out->chip     = stub_chip() && !stub_chip_old();
}
void bt_link_set_ptt_keys(const uint8_t bda[6], bool on)
{
    memset(&stub_pk, 0, sizeof stub_pk);
    stub_pk.on = on && bda;
    if (stub_pk.on) memcpy(stub_pk.bda, bda, 6);
}
bool bt_link_set_kind(const uint8_t bda[6], uint8_t kind) { (void)bda; (void)kind; return false; }
bool bt_link_set_level(const uint8_t bda[6], int db) { (void)bda; (void)db; return false; }
uint32_t bt_link_speaker_delay_ms(void) { return 0; }
uint8_t bt_link_speaker_volume(void) { return 0; }
void bt_link_status(bt_link_status_t *out)
{
    memset(out, 0, sizeof *out);
    if (!stub_chip()) return;
    out->companion = true;
    snprintf(out->version, sizeof out->version, "%s", stub_chip_old() ? "v0.0.0-stub-old" : "v0.0.0-stub");
    out->proto    = stub_chip_old() ? 6 : BTL_PROTO;
    out->flags    = BTL_HELLO_SPEAKERS | BTL_HELLO_AV_VOLUME | (stub_chip_old() ? 0 : BTL_HELLO_PTT_KEYS);
    out->hs.link  = BTL_LINK_CONNECTED;
    out->hs.audio = BTL_AUDIO_MSBC_16K;
    memcpy(out->hs.bda, stub_hs_bda, 6);
    snprintf(out->hs.name, sizeof out->hs.name, "%s", getenv("VFO_STUB_BT_NAME"));
    out->hs.kind = BTL_KIND_HEADSET;
    out->hs.spk = out->hs.mic = 12;
}
bool bt_link_update_blocked(const uint8_t sha[8], char *why, size_t cap) { (void)sha; if (cap) why[0] = 0; return false; }
bool bt_link_update_holding(void) { return false; }
esp_err_t bt_link_update_start(uint8_t *img, size_t len, const uint8_t sha256[32], bool forced)
{
    (void)img; (void)len; (void)sha256; (void)forced;
    return ESP_ERR_INVALID_STATE;
}
void bt_link_update_status(bt_link_upd_t *out) { memset(out, 0, sizeof *out); }

/* ------------------------------------------------- the face, the board */

void ui_screen_set(const net_screen_t *s) { (void)s; }
void ui_clock_changed(void) {}
void ui_set_brightness(uint8_t percent) { (void)percent; }
void ui_set_turned(bool turned) { shim_say("@UI_TURNED %d", turned); }
bool ui_level_open(void) { return true; }
void ui_trim_changed(void) {}
void ui_set_levels(uint8_t volume, uint8_t mic) { (void)volume; (void)mic; }
void ui_updating_show(void) {}
void ui_updating_hide(void) {}
void ui_updating_progress(int pct) { (void)pct; }
void ui_updating_result(bool ok, const char *msg) { (void)ok; (void)msg; }
void ui_switching(const char *name) { (void)name; }
/* No face on the PC to take a picture of: GET /api/screenshot says so. */
uint16_t *ui_snapshot(uint32_t *w, uint32_t *h) { (void)w; (void)h; return NULL; }
void board_power_get(board_power_t *out) { memset(out, 0, sizeof *out); }
void audio_in_set_gain(uint8_t pct) { (void)pct; }
void audio_out_set_volume(uint8_t vol) { (void)vol; }
void audio_out_set_jack_level(uint8_t db) { (void)db; }

/* ------------------------------------------------- the chip */

const esp_app_desc_t *esp_app_get_description(void)
{
#if VFO_RADIO_OPENX6X00 && VFO_BT_RADIO
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-openx6bt",
#elif VFO_RADIO_OPENX6X00
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-openx6x00",
#elif VFO_RADIO_ICOM && VFO_BT_RADIO
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-icombt",
#elif VFO_RADIO_ICOM
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-icom",
#elif VFO_RADIO_SVXCONNECT
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-svxconnect",
#elif VFO_RADIO_WEBSDR
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-websdr",
#elif VFO_RADIO_MULTIFLEX
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-multiflex",
#else
    static const esp_app_desc_t d = { .version = "1.20.0-host", .project_name = "vfo-knob-owrx",
#endif
                                      .time = "00:00:00", .date = "Oct  8 2026", .idf_ver = "host" };
    return &d;
}
esp_err_t esp_core_dump_image_get(size_t *addr, size_t *size) { (void)addr; (void)size; return ESP_ERR_NOT_FOUND; }
esp_err_t esp_flash_read(esp_flash_t *chip, void *buf, uint32_t addr, uint32_t len)
{
    (void)chip; (void)buf; (void)addr; (void)len;
    return ESP_FAIL;
}
void esp_restart(void)
{
    shim_say("@RESTART");
    exit(0);
}
uint32_t ulTaskGetIdleRunTimeCounterForCore(int core) { (void)core; return 0; }
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t t) { (void)t; return 4096; }
