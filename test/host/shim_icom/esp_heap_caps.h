/* Host shim for the icom harness: and the largest free block, for a log line. */
#ifndef SHIM_ICOM_ESP_HEAP_CAPS_H
#define SHIM_ICOM_ESP_HEAP_CAPS_H
#include_next "esp_heap_caps.h"
#define heap_caps_get_largest_free_block(caps) ((size_t)64 * 1024)
#endif
