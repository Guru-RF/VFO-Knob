/* Host shim for the update harness: an image's header and its segments',
 * laid out as ESP-IDF 5.5 has them; and this chip, an ESP32-S3. */
#ifndef SHIM_OTA_APP_FORMAT_H
#define SHIM_OTA_APP_FORMAT_H
#include <assert.h>
#include <stdint.h>
#define ESP_IMAGE_HEADER_MAGIC      0xE9
#define ESP_CHIP_ID_ESP32           0
#define CONFIG_IDF_FIRMWARE_CHIP_ID 9
typedef struct {
    uint8_t  magic, segment_count, spi_mode, spi_speed_size;
    uint32_t entry_addr;
    uint8_t  wp_pin, spi_pin_drv[3];
    uint16_t chip_id;
    uint8_t  rest[10];
} __attribute__((packed)) esp_image_header_t;
typedef struct { uint32_t load_addr, data_len; } esp_image_segment_header_t;
static_assert(sizeof(esp_image_header_t) == 24 && sizeof(esp_image_segment_header_t) == 8, "as in ESP-IDF");
#endif
