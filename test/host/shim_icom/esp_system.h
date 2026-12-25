/* Host shim for the icom harness: and what runs on the way down to a restart. */
#ifndef SHIM_ICOM_ESP_SYSTEM_H
#define SHIM_ICOM_ESP_SYSTEM_H
#include_next "esp_system.h"
#include "esp_err.h"
typedef void (*shutdown_handler_t)(void);
esp_err_t esp_register_shutdown_handler(shutdown_handler_t handle);
#endif
