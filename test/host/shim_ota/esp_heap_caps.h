/* Host shim for the update harness: and the room for DMA. */
#ifndef SHIM_OTA_HEAP_CAPS_H
#define SHIM_OTA_HEAP_CAPS_H
#include_next <esp_heap_caps.h>
#define MALLOC_CAP_DMA (1 << 3)
#define heap_caps_get_largest_free_block(caps) ((size_t)64 * 1024)
#endif
