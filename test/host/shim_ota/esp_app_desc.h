/* Host shim for the update harness: an image's description, laid out as
 * ESP-IDF 5.5 has it. */
#ifndef SHIM_ESP_APP_DESC_H
#define SHIM_ESP_APP_DESC_H
#include <assert.h>
#include <stdint.h>
#define ESP_APP_DESC_MAGIC_WORD 0xABCD5432u
typedef struct {
    uint32_t magic_word, secure_version, reserv1[2];
    char     version[32], project_name[32], time[16], date[16], idf_ver[32];
    uint8_t  app_elf_sha256[32], reserv2[80];
} esp_app_desc_t;
static_assert(sizeof(esp_app_desc_t) == 256, "as in ESP-IDF");
const esp_app_desc_t *esp_app_get_description(void);
#endif
