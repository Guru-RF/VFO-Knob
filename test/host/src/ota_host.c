/* The knob's own update code on the PC: components/ota/ota.c whole, as every
 * firmware has it, and with VFO_RADIO_SETUP the setup firmware's picker beside
 * it, out of main/app_main.c (lift.py). One run is one knob, doing one thing;
 * retired.py says which, and reads what comes of it.
 *
 *   ota_host <server> <card> <project> <version> <what> [<argument> ...]
 *
 *     server    what the firmware branch holds, as a directory; "-": no way to it
 *     card      the microSD card's folder; "-": no card
 *     project   the firmware the knob runs, and its version
 *
 *     check                 the automatic look for a newer release
 *     update                ...and its install, the operator having said yes
 *     switch <radio>        another radio's firmware, by its key
 *     upload <radio> <file> an image from the configuration page
 *     pick <name>           the setup firmware's list, once: the choice named
 *                           so tapped, "" for none of them (the WiFi's)
 *
 * A line for each thing done, tabs between: GET a file asked of the server,
 * ERASE and BOOT the update slot's, with what it then starts and the image's
 * sha256, CHOICE a line of the list, SAY a screen, STATUS the end.
 *
 * Stand-ins: the server is a directory; the slot is RAM; and of the signature
 * in an image's last sector only the hash of the rest is looked at, not whose
 * it is, which takes the owner's key to make -- so an image changed or cut is
 * refused where the knob refuses it, and one signed by another is not told. */
#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "ota.h"
#include "sd_cache.h"

#define SERVER "https://raw.githubusercontent.com/Guru-RF/VFO-Knob/firmware/"
#define SECTOR 4096

static const char    *s_server, *s_card;
static esp_app_desc_t s_me;

static void hex_of(const uint8_t *data, size_t n, char hex[65])
{
    uint8_t d[32];
    mbedtls_sha256(data, n, d, 0);
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", d[i]);
}

/* ------------------------------------------------------------ the system */

const esp_app_desc_t *esp_app_get_description(void) { return &s_me; }

const char *esp_err_to_name(esp_err_t e)
{
    static char s[16];
    snprintf(s, sizeof s, "0x%x", (unsigned)e);
    return s;
}

void shim_log(char lv, const char *tag, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "%c %s: ", lv, tag);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void shim_enter(portMUX_TYPE *m) { (void)m; }
void shim_exit(portMUX_TYPE *m) { (void)m; }

int64_t esp_timer_get_time(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

/* The next automatic look is hours away. */
esp_err_t esp_timer_create(const esp_timer_create_args_t *a, esp_timer_handle_t *out)
{
    (void)a;
    *out = NULL;
    return ESP_OK;
}
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { (void)t; (void)us; return ESP_OK; }
esp_err_t esp_timer_stop(esp_timer_handle_t t) { (void)t; return ESP_OK; }
esp_err_t esp_timer_delete(esp_timer_handle_t t) { (void)t; return ESP_OK; }

/* A task runs where it is started, to its end or to where it would wait for
 * work, and the starter goes on after it: no two at once, every run the same. */
static jmp_buf *s_out;
static uint32_t s_jobs;

static void run(TaskFunction_t fn, void *arg)
{
    jmp_buf here;
    jmp_buf *volatile was = s_out;
    s_out = &here;
    if (!setjmp(here)) fn(arg);
    s_out = was;
}

void vTaskDelay(TickType_t ticks) { (void)ticks; }
void vTaskDelete(TaskHandle_t t) { (void)t; longjmp(*s_out, 1); }

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *name, uint32_t stack, void *arg, int prio,
                                   TaskHandle_t *out, int core)
{
    (void)name; (void)stack; (void)prio; (void)core;
    if (out) *out = NULL;
    run(fn, arg);
    return pdPASS;
}

TaskHandle_t xTaskCreateStaticPinnedToCore(TaskFunction_t fn, const char *name, uint32_t depth, void *arg, int prio,
                                           StackType_t *stack, StaticTask_t *tcb, int core)
{
    (void)name; (void)depth; (void)prio; (void)core;
    *tcb = (StaticTask_t){ fn, arg, stack };
    run(fn, arg);
    return tcb;
}

BaseType_t xTaskNotify(TaskHandle_t t, uint32_t bits, int how)
{
    (void)how;
    const StaticTask_t *k = t;
    s_jobs |= bits;
    run(k->fn, k->arg);
    return pdPASS;
}

BaseType_t xTaskNotifyWait(uint32_t clear_in, uint32_t clear_out, uint32_t *bits, TickType_t wait)
{
    (void)clear_in; (void)clear_out; (void)wait;
    if (!s_jobs) longjmp(*s_out, 1);
    *bits = s_jobs;
    s_jobs = 0;
    return pdTRUE;
}

/* ------------------------------------------------------------- the server */

esp_err_t esp_crt_bundle_attach(void *conf) { (void)conf; return ESP_OK; }     /* no TLS here */

struct esp_http_client {
    char    url[300];
    FILE   *f;
    int64_t size, got;
    int     status;
};

/* A file of the server's, open; its size. NULL: none there. */
static FILE *served(const char *url, int64_t *size)
{
    char path[600];
    if (strncmp(url, SERVER, strlen(SERVER))) {
        printf("ELSEWHERE\t%s\n", url);
        exit(3);
    }
    printf("GET\t%s\n", url + strlen(SERVER));
    snprintf(path, sizeof path, "%s/%s", s_server, url + strlen(SERVER));
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return NULL;
    *size = st.st_size;
    return fopen(path, "rb");
}

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c)
{
    struct esp_http_client *h = calloc(1, sizeof *h);
    esp_http_client_set_url(h, c->url);
    return h;
}

esp_err_t esp_http_client_set_url(esp_http_client_handle_t h, const char *url)
{
    return strlcpy(h->url, url, sizeof h->url) < sizeof h->url ? ESP_OK : ESP_ERR_INVALID_ARG;
}

esp_err_t esp_http_client_set_header(esp_http_client_handle_t h, const char *key, const char *value)
{
    (void)h; (void)key; (void)value;
    return ESP_OK;
}

esp_err_t esp_http_client_open(esp_http_client_handle_t h, int write_len)
{
    (void)write_len;
    if (!strcmp(s_server, "-")) return ESP_ERR_HTTP_CONNECT;
    esp_http_client_close(h);
    h->got = h->size = 0;
    h->f = served(h->url, &h->size);
    h->status = h->f ? 200 : 404;
    return ESP_OK;
}

int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h) { return h->size; }
int     esp_http_client_get_status_code(esp_http_client_handle_t h) { return h->status; }
int64_t esp_http_client_get_content_length(esp_http_client_handle_t h) { return h->size; }

int esp_http_client_read(esp_http_client_handle_t h, char *buf, int len)
{
    const int n = h->f ? (int)fread(buf, 1, (size_t)len, h->f) : 0;
    h->got += n;
    return n;
}

int  esp_http_client_read_response(esp_http_client_handle_t h, char *buf, int len) { return esp_http_client_read(h, buf, len); }
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h) { return h->got == h->size; }
bool esp_http_client_is_persistent_connection(esp_http_client_handle_t h) { (void)h; return true; }

esp_err_t esp_http_client_close(esp_http_client_handle_t h)
{
    if (h->f) fclose(h->f);
    h->f = NULL;
    return ESP_OK;
}

esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h)
{
    esp_http_client_close(h);
    free(h);
    return ESP_OK;
}

/* --------------------------------------------------------- the update slot */

static const esp_partition_t RUNNING = { "ota_0", 0x300000 }, SLOT = { "ota_1", 0x300000 };
static const esp_partition_t *s_boot = &RUNNING;
static uint8_t s_slot[0x300000];
static size_t  s_len;

const esp_partition_t *esp_ota_get_running_partition(void) { return &RUNNING; }
const esp_partition_t *esp_ota_get_boot_partition(void) { return s_boot; }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from) { (void)from; return &SLOT; }

esp_err_t esp_ota_begin(const esp_partition_t *p, size_t size, esp_ota_handle_t *out)
{
    (void)p; (void)size;
    puts("ERASE");
    memset(s_slot, 0xFF, sizeof s_slot);
    s_len = 0;
    *out = 1;
    return ESP_OK;
}

esp_err_t esp_ota_write(esp_ota_handle_t h, const void *data, size_t n)
{
    (void)h;
    if (n > sizeof s_slot - s_len) return ESP_ERR_INVALID_SIZE;
    memcpy(s_slot + s_len, data, n);
    s_len += n;
    return ESP_OK;
}

/* This chip's, whole, and with a signature's block after it: its magic, its
 * version, two bytes of nothing, and the hash of what it is for. */
esp_err_t esp_ota_end(esp_ota_handle_t h)
{
    (void)h;
    const esp_image_header_t *i = (const esp_image_header_t *)s_slot;
    if (s_len < 2 * SECTOR || i->magic != ESP_IMAGE_HEADER_MAGIC || i->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID)
        return ESP_ERR_OTA_VALIDATE_FAILED;
    const uint8_t *sig = s_slot + s_len - SECTOR;
    uint8_t is[32];
    mbedtls_sha256(s_slot, s_len - SECTOR, is, 0);
    return sig[0] == 0xE7 && sig[1] == 2 && !memcmp(sig + 4, is, sizeof is) ? ESP_OK : ESP_ERR_OTA_VALIDATE_FAILED;
}

esp_err_t esp_ota_abort(esp_ota_handle_t h) { (void)h; return ESP_OK; }

esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *out)
{
    (void)p;
    memcpy(out, s_slot + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t), sizeof *out);
    return out->magic_word == ESP_APP_DESC_MAGIC_WORD ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p)
{
    esp_app_desc_t d;
    char hex[65];
    esp_ota_get_partition_description(p, &d);
    hex_of(s_slot, s_len, hex);
    printf("BOOT\t%.32s\t%.32s\t%s\n", d.project_name, d.version, hex);
    s_boot = p;
    return ESP_OK;
}

esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *out)
{
    (void)p;
    *out = ESP_OTA_IMG_VALID;
    return ESP_OK;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) { return ESP_OK; }

esp_err_t esp_partition_read(const esp_partition_t *p, size_t at, void *out, size_t n)
{
    (void)p;
    memcpy(out, s_slot + at, n);
    return ESP_OK;
}

/* A download straight into the slot: its header first, erased only for the rest. */
static struct { FILE *f; int64_t size; esp_ota_handle_t to; } s_dl;

esp_err_t esp_https_ota_begin(const esp_https_ota_config_t *c, esp_https_ota_handle_t *out)
{
    s_dl.to = 0;
    s_dl.f  = strcmp(s_server, "-") ? served(c->http_config->url, &s_dl.size) : NULL;
    *out = s_dl.f ? &s_dl : NULL;
    return s_dl.f ? ESP_OK : ESP_FAIL;
}

esp_err_t esp_https_ota_get_img_desc(esp_https_ota_handle_t h, esp_app_desc_t *out)
{
    (void)h;
    if (fseek(s_dl.f, sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t), SEEK_SET) ||
        fread(out, sizeof *out, 1, s_dl.f) != 1 || out->magic_word != ESP_APP_DESC_MAGIC_WORD)
        return ESP_FAIL;
    rewind(s_dl.f);
    return ESP_OK;
}

esp_err_t esp_https_ota_perform(esp_https_ota_handle_t h)
{
    (void)h;
    uint8_t buf[1024];
    if (!s_dl.to) esp_ota_begin(&SLOT, (size_t)s_dl.size, &s_dl.to);
    const size_t n = fread(buf, 1, sizeof buf, s_dl.f);
    if (!n) return ESP_OK;
    const esp_err_t e = esp_ota_write(s_dl.to, buf, n);
    return e == ESP_OK ? ESP_ERR_HTTPS_OTA_IN_PROGRESS : e;
}

int  esp_https_ota_get_image_size(esp_https_ota_handle_t h) { (void)h; return (int)s_dl.size; }
int  esp_https_ota_get_image_len_read(esp_https_ota_handle_t h) { (void)h; return (int)s_len; }
bool esp_https_ota_is_complete_data_received(esp_https_ota_handle_t h) { (void)h; return (int64_t)s_len == s_dl.size; }

esp_err_t esp_https_ota_abort(esp_https_ota_handle_t h)
{
    (void)h;
    fclose(s_dl.f);
    return ESP_OK;
}

esp_err_t esp_https_ota_finish(esp_https_ota_handle_t h)
{
    esp_https_ota_abort(h);
    const esp_err_t e = esp_ota_end(s_dl.to);
    return e == ESP_OK ? esp_ota_set_boot_partition(&SLOT) : e;
}

/* ------------------------------------------ the SD card (components/sd_cache) */

/* Its files are named as sd_cache.c names them: a radio's key, its first
 * eight letters and digits. */
static const char *card_file(const char *radio, const char *ext)
{
    static char path[600];
    char code[9] = "";
    size_t n = 0;
    for (const char *p = radio; *p && n < 8; p++)
        if (isalnum((unsigned char)*p)) code[n++] = (char)toupper((unsigned char)*p);
    code[n] = 0;
    snprintf(path, sizeof path, "%s/%s.%s", s_card, code, ext);
    return path;
}

static esp_err_t text_in(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    const size_t n = fread(buf, 1, cap, f);
    fclose(f);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    buf[n] = 0;
    return ESP_OK;
}

static esp_err_t text_out(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return ESP_FAIL;
    fputs(text, f);
    return fclose(f) ? ESP_FAIL : ESP_OK;
}

bool sdc_mount(void) { return strcmp(s_card, "-") != 0; }
void sdc_unmount(void) {}
void sdc_log_state(void) {}
bool sdc_room(const char *radio, size_t bytes) { (void)radio; (void)bytes; return true; }
esp_err_t sdc_manifest(const char *radio, char *buf, size_t cap) { return text_in(card_file(radio, "JSN"), buf, cap); }
esp_err_t sdc_index_save(const char *json) { return text_out(card_file("index", "JSN"), json); }
esp_err_t sdc_index_load(char *buf, size_t cap) { return text_in(card_file("index", "JSN"), buf, cap); }

FILE *sdc_image_open(const char *radio, size_t *size)
{
    struct stat st;
    const char *path = card_file(radio, "BIN");
    if (stat(path, &st)) return NULL;
    if (size) *size = (size_t)st.st_size;
    return fopen(path, "rb");
}

bool sdc_image_ok(const char *radio, const char *sha256_hex)
{
    size_t n = 0;
    FILE *f = sdc_image_open(radio, &n);
    if (!f) return false;
    uint8_t *img = malloc(n + 1);
    char hex[65] = "";
    if (fread(img, 1, n, f) == n) hex_of(img, n, hex);
    fclose(f);
    free(img);
    return !strcasecmp(hex, sha256_hex);
}

FILE *sdc_image_create(const char *radio) { return fopen(card_file(radio, "TMP"), "wb"); }
void  sdc_image_discard(const char *radio) { remove(card_file(radio, "TMP")); }

esp_err_t sdc_image_commit(const char *radio, const char *manifest)
{
    char from[600];
    strlcpy(from, card_file(radio, "TMP"), sizeof from);
    if (rename(from, card_file(radio, "BIN"))) return ESP_FAIL;
    return text_out(card_file(radio, "JSN"), manifest);
}

/* ---------------------------------------------------- the setup firmware */

static void status(const char *what)
{
    static const char *const PHASE[] = { [OTA_IDLE] = "idle", [OTA_CHECKING] = "checking",
        [OTA_UP_TO_DATE] = "up to date", [OTA_DOWNLOADING] = "downloading",
        [OTA_DONE_REBOOT_NEEDED] = "installed", [OTA_FAILED] = "failed" };
    ota_status_t o;
    ota_get_status(&o);
    printf("STATUS\t%s\t%s\t%s\t%s\n", what, PHASE[o.phase], o.message, o.newer ? "newer" : "");
}

#if VFO_RADIO_SETUP
#include "net_prov.h"
#include "ui.h"

static const char *TAG = "app";
static volatile bool s_fill_stop, s_fill_running;    /* app_main.c's, beside its pieces */
static void boot_ok_now(void) {}
static __attribute__((noreturn)) void esp_restart(void)
{
    status("restart");
    exit(0);
}

static const char *s_want;                 /* what is tapped, once: then the WiFi */
static char        s_names[UI_CHOICES][24];
static int         s_n;

void net_prov_tick(void) {}
void ui_updating_show(void) {}
void ui_updating_progress(int percent) { (void)percent; }
void ui_updating_result(bool ok, const char *message) { printf("SAY\t%s\t%s\n", ok ? "done" : "failed", message); }
void ui_updating_hide(void) {}

void ui_setup_show(const char *title, const char *text)
{
    printf("SAY\t%s\t", title);
    for (const char *p = text; *p; p++) putchar(*p == '\n' ? ' ' : *p);
    putchar('\n');
    if (!strncmp(text, "None found", 10)) exit(0);       /* it would look again, for ever */
}

void ui_ask_choice_beta(const char titles[][12], const char names[][24], const bool beta[], uint8_t n, uint8_t def)
{
    (void)def;
    s_n = n;
    for (int i = 0; i < n; i++) {
        strlcpy(s_names[i], names[i], sizeof s_names[i]);
        printf("CHOICE\t%s\t%s\t%s\n", titles[i], names[i], beta[i] ? "beta" : "");
    }
}

int ui_take_choice(void)
{
    const char *want = s_want;
    s_want = "";
    for (int i = 0; i < s_n && *want; i++)
        if (!strcmp(s_names[i], want)) return i;
    if (*want) printf("SAY\tnot offered\t%s\n", want);
    return s_n - 1;
}

#include "setup_pick.inc"
#endif

/* -------------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 6) return 2;
    s_server = argv[1];
    s_card   = argv[2];
    s_me.magic_word = ESP_APP_DESC_MAGIC_WORD;
    strlcpy(s_me.project_name, argv[3], sizeof s_me.project_name);
    strlcpy(s_me.version, argv[4], sizeof s_me.version);
    const char *what = argv[5], *arg = argc > 6 ? argv[6] : "";
    esp_err_t e = ESP_OK;
    ota_init();
    ota_set_interval(24);
    if (!strcmp(what, "check")) {
        e = ota_start_check(false);
    } else if (!strcmp(what, "update")) {
        e = ota_start_check(true);
    } else if (!strcmp(what, "switch")) {
        e = ota_start_switch(arg);
    } else if (!strcmp(what, "upload") && argc > 7) {
        FILE *f = fopen(argv[7], "rb");
        uint8_t buf[2048];
        size_t n;
        if (!f) return 2;
        e = ota_upload_begin(arg, 0);
        while (e == ESP_OK && (n = fread(buf, 1, sizeof buf, f)) > 0) e = ota_upload_write(buf, n);
        if (e == ESP_OK) e = ota_upload_end();
        fclose(f);
#if VFO_RADIO_SETUP
    } else if (!strcmp(what, "pick")) {
        s_want = arg;
        setup_pick();
#endif
    } else {
        return 2;
    }
    status(e == ESP_OK ? "ok" : esp_err_to_name(e));
    return 0;
}
