/* Native radio rows. Thetis performs the same crop and scaling on the
 * server, so its client keeps the original TD decoder and zoom feedback. */
#include "pan_samples.h"
#include "spectrum_cfg.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include <stdatomic.h>

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static atomic_bool wanted;
static bool fresh;
static int64_t center;
static pan_line_t *latest;

bool pan_wanted(void) { return atomic_load(&wanted); }

void pan_request(bool on)
{
    taskENTER_CRITICAL(&lock);
    atomic_store(&wanted, on);
    if (!on) fresh = false;
    taskEXIT_CRITICAL(&lock);
}

/* One producer (the radio task), one consumer (the LVGL timer). No LVGL
 * calls here. Allocate the two rows only when the radio supplies samples. */
void pan_submit(const pan_samples_t *s, int64_t vfo, uint32_t now)
{
    static uint32_t last;
    if (!pan_wanted() || !vfo) return;
    int64_t left = s->center - s->span / 2;
    if (vfo < left || vfo > left + s->span) return;
    spectrum_cfg_t cfg;
    spectrum_read(&cfg);
    if (now - last < 1000u / cfg.v[SP_FPS]) return;
    if (!latest) {
        latest = heap_caps_calloc(2, sizeof *latest, MALLOC_CAP_SPIRAM);
        if (!latest) return;
    }
    if (!pan_resample(&latest[1], s, vfo, spectrum_span(&cfg, vfo),
                      cfg.v[SP_MIN], cfg.v[SP_MAX])) return;
    last = now;
    taskENTER_CRITICAL(&lock);
    if (pan_wanted()) {
        latest[0] = latest[1];
        center = s->center;
        fresh = true;
    }
    taskEXIT_CRITICAL(&lock);
}

bool pan_read(pan_line_t *line, int64_t *dds)
{
    taskENTER_CRITICAL(&lock);
    bool ready = fresh;
    if (ready && line) {
        *line = *latest;
        *dds = center;
        fresh = false;
    }
    taskEXIT_CRITICAL(&lock);
    return ready;
}
