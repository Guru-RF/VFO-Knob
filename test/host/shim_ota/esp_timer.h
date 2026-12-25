/* Host shim for the update harness: and a timer that comes again. */
#ifndef SHIM_OTA_TIMER_H
#define SHIM_OTA_TIMER_H
#include_next <esp_timer.h>
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t period_us);
esp_err_t esp_timer_delete(esp_timer_handle_t t);
#endif
