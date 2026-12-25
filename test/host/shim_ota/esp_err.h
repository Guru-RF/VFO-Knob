/* Host shim for the update harness (src/ota_host.c): the few errors more that
 * components/ota tells apart, and the types ESP-IDF's brings with it. The
 * headers here ask for each other in <>: found beside the one that asks, a
 * header's own #include_next would find itself. */
#ifndef SHIM_OTA_ERR_H
#define SHIM_OTA_ERR_H
#include <stddef.h>
#include <stdint.h>
#include_next <esp_err.h>
#define ESP_ERR_INVALID_RESPONSE 0x108
#define ESP_ERR_INVALID_CRC      0x109
#define ESP_ERR_INVALID_VERSION  0x10A
#endif
