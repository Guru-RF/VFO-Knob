/* The icom firmware's client -- components/icom_client on vfo_core's PTT and
 * tuning, as the firmware builds them -- run on the PC against tools/
 * mock_icom.py, a radio that is only state. One run of this program is one
 * boot of the knob: its settings are a file that outlives the run (SHIM_NVS),
 * and so is its RTC memory (SHIM_RTC), which a restart leaves as it was.
 * test/host/icom_client.py drives it and asks the mock what it saw.
 *
 *   icom_host ADDRESS PORT     the radio, and its control port
 *
 * A command a line on stdin, among them the ones app_main.c gives the client:
 *
 *   toggle | key | unkey       the slab's tap; a hold, a headset, a hand mic
 *   tune HZ | mode M | squelch P
 *   mic knob|radio             Transmit with (net_prov_tx_mic)
 *   state                      @STATE link=.. model=".." f=.. mode=.. ...
 *   pitch                      @PITCH hz=..: what has been heard since the last
 *   restart                    as after an update: @RESTART, exit status 7
 *   quit                       the power pulled: no goodbye
 *
 * and unasked, each time one of them changes:
 *
 *   @PTT state=ON tx=1 rung=0 refused=0 mic=1 link=READY t=1234 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "audio_in.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "net_prov.h"
#include "ptt_fsm.h"
#include "radio.h"
#include "shim.h"

static const char *LINK[] = { "DOWN", "CONNECTING", "GREETING", "READY", "DEGRADED" };

/* ------------------------------------------------------- RTC memory */

extern char __start_rtc_noinit[], __stop_rtc_noinit[];     /* esp_attr.h's section */

static void rtc_load(void)
{
    const size_t n = (size_t)(__stop_rtc_noinit - __start_rtc_noinit);
    memset(__start_rtc_noinit, 0xA5, n);                   /* at power-on: rubbish */
    FILE *f = fopen(getenv("SHIM_RTC"), "rb");
    if (!f) return;
    if (fread(__start_rtc_noinit, 1, n, f) != n) shim_say("@RTC of another build");
    fclose(f);
}

static void rtc_save(void)
{
    FILE *f = fopen(getenv("SHIM_RTC"), "wb");
    if (!f) return;
    fwrite(__start_rtc_noinit, 1, (size_t)(__stop_rtc_noinit - __start_rtc_noinit), f);
    fclose(f);
}

/* --------------------------------------------- the rest of the knob */

static shutdown_handler_t s_down;
esp_err_t esp_register_shutdown_handler(shutdown_handler_t h) { s_down = h; return ESP_OK; }

/* The PTT ladder's last rung, or the knob's own: the handler, then gone. */
void esp_restart(void)
{
    if (s_down) s_down();
    rtc_save();
    shim_say("@RESTART");
    _exit(7);
}

BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *name, uint32_t stack, void *arg,
                                   int prio, TaskHandle_t *out, int core)
{
    return xTaskCreatePinnedToCoreWithCaps(fn, name, stack, arg, prio, out, core, 0);
}

struct icom_queue { pthread_mutex_t m; unsigned n, item, head, count; char *buf; };

QueueHandle_t xQueueCreate(unsigned n, unsigned item)
{
    QueueHandle_t q = calloc(1, sizeof *q);
    pthread_mutex_init(&q->m, NULL);
    q->n = n;
    q->item = item;
    q->buf = calloc(n, item);
    return q;
}

BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    (void)wait;
    pthread_mutex_lock(&q->m);
    const bool ok = q->count < q->n;
    if (ok) memcpy(q->buf + (size_t)((q->head + q->count++) % q->n) * q->item, item, q->item);
    pthread_mutex_unlock(&q->m);
    return ok;
}

BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    (void)wait;
    pthread_mutex_lock(&q->m);
    const bool ok = q->count > 0;
    if (ok) {
        memcpy(item, q->buf + (size_t)q->head * q->item, q->item);
        q->head = (q->head + 1) % q->n;
        q->count--;
    }
    pthread_mutex_unlock(&q->m);
    return ok;
}

BaseType_t xQueueReset(QueueHandle_t q)
{
    pthread_mutex_lock(&q->m);
    q->head = q->count = 0;
    pthread_mutex_unlock(&q->m);
    return pdPASS;
}

/* The configuration page's. */
static volatile uint8_t s_tx_mic = NET_TX_KNOB;
uint8_t net_prov_tx_mic(void) { return s_tx_mic; }
uint8_t net_prov_sat_track(void) { return NET_SAT_OFF; }

/* The knob's microphone. Each over hears the same numbers from the first on,
 * so that the test can tell every sample that reached the radio: mic(k) in
 * icom_client.py. Off, it has nothing to give, and the client sends silence. */
static pthread_mutex_t s_mic_m = PTHREAD_MUTEX_INITIALIZER;
static bool            s_mic;
static uint32_t        s_mic_k;

void audio_in_set_active(bool on)
{
    pthread_mutex_lock(&s_mic_m);
    if (on && !s_mic) s_mic_k = 0;
    s_mic = on;
    pthread_mutex_unlock(&s_mic_m);
}

bool audio_in_active(void)
{
    pthread_mutex_lock(&s_mic_m);
    const bool on = s_mic;
    pthread_mutex_unlock(&s_mic_m);
    return on;
}

bool audio_in_take(int16_t *out, size_t samples)
{
    pthread_mutex_lock(&s_mic_m);
    const bool on = s_mic;
    for (size_t i = 0; on && i < samples; i++, s_mic_k++) out[i] = (int16_t)((s_mic_k * 7919u + 1234u) % 30001u) - 15000;
    pthread_mutex_unlock(&s_mic_m);
    return on;
}

/* ------------------------------------------------------- the harness */

static void *watch(void *arg)
{
    (void)arg;
    char was[160] = "";
    for (;; usleep(1000)) {
        static radio_status_t st;
        radio_get_status(&st);
        char now[160];
        snprintf(now, sizeof now, "state=%s tx=%d rung=%u refused=%u mic=%d link=%s",
                 ptt_state_name((ptt_state_t)st.ptt_state), st.tx, (unsigned)st.ptt_rung,
                 (unsigned)st.ptt_refusals, audio_in_active(), LINK[st.link]);
        if (!strcmp(now, was)) continue;
        strcpy(was, now);
        shim_say("@PTT %s t=%lld", now, (long long)(esp_timer_get_time() / 1000));
    }
    return NULL;
}

static void state(void)
{
    static radio_status_t st;
    radio_get_status(&st);
    shim_say("@STATE link=%s model=\"%s\" f=%lld mode=%s max_w=%u rx_only=%d has_squelch=%d have_squelch=%d "
             "squelch=%u has_tuner=%d has_memories=%d has_standby=%d n_rx=%u rx=%u may_key=%d on_air=%d "
             "connects=%u closes=%u close=\"%s\" sent=%u failed=%u why=\"%s\"",
             LINK[st.link], st.model, (long long)st.f_server, st.mode, (unsigned)st.max_w, st.rx_only,
             st.has_squelch, st.have_squelch, (unsigned)st.squelch_pct, st.has_tuner, st.has_memories,
             st.has_standby, (unsigned)st.n_rx, (unsigned)st.rx, st.permit == PERMIT_ALL, radio_on_air(),
             (unsigned)st.connects, (unsigned)st.closes, st.last_close, (unsigned)st.txa_sent,
             (unsigned)st.txa_failed, st.tx_why);
}

int main(int argc, char **argv)
{
    if (argc != 3 || !getenv("SHIM_NVS") || !getenv("SHIM_RTC")) {
        fprintf(stderr, "usage: SHIM_NVS=FILE SHIM_RTC=FILE icom_host ADDRESS PORT < commands\n");
        return 2;
    }
    rtc_load();
    if (radio_start(argv[1], (uint16_t)atoi(argv[2]), "knob", "loopback") != ESP_OK) return 1;
    pthread_t th;
    pthread_create(&th, NULL, watch, NULL);
    pthread_detach(th);

    char line[80], arg[40];
    long long n;
    while (fgets(line, sizeof line, stdin)) {
        if (!strncmp(line, "toggle", 6))                radio_ptt_toggle();
        else if (!strncmp(line, "key", 3))              radio_ptt_key();
        else if (!strncmp(line, "unkey", 5))            radio_ptt_unkey();
        else if (sscanf(line, "tune %lld", &n) == 1)    radio_goto_freq(n);
        else if (sscanf(line, "mode %39s", arg) == 1)   radio_set_mode(arg);
        else if (sscanf(line, "squelch %lld", &n) == 1) radio_set_squelch((uint8_t)n);
        else if (sscanf(line, "mic %39s", arg) == 1)    s_tx_mic = arg[0] == 'r' ? NET_TX_RADIO : NET_TX_KNOB;
        else if (!strncmp(line, "state", 5))            state();
        else if (!strncmp(line, "pitch", 5)) {
            uint64_t k;
            const double hz = shim_pitch(&k);
            shim_say("@PITCH hz=%.1f samples=%llu", hz, (unsigned long long)k);
            shim_pitch_reset();
        }
        else if (!strncmp(line, "restart", 7))          esp_restart();
        else break;
    }
    _exit(0);
}
