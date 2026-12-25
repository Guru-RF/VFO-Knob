/* Host shim for the update harness: ESP-IDF's download straight into the
 * update slot. */
#ifndef SHIM_OTA_HTTPS_OTA_H
#define SHIM_OTA_HTTPS_OTA_H
#include <esp_app_desc.h>
#include <esp_http_client.h>
#define ESP_ERR_HTTPS_OTA_IN_PROGRESS 0x9001
typedef void *esp_https_ota_handle_t;
typedef struct {
    const esp_http_client_config_t *http_config;
    bool                            bulk_flash_erase;
} esp_https_ota_config_t;
esp_err_t esp_https_ota_begin(const esp_https_ota_config_t *c, esp_https_ota_handle_t *out);
esp_err_t esp_https_ota_get_img_desc(esp_https_ota_handle_t h, esp_app_desc_t *out);
esp_err_t esp_https_ota_perform(esp_https_ota_handle_t h);
int       esp_https_ota_get_image_size(esp_https_ota_handle_t h);
int       esp_https_ota_get_image_len_read(esp_https_ota_handle_t h);
bool      esp_https_ota_is_complete_data_received(esp_https_ota_handle_t h);
esp_err_t esp_https_ota_finish(esp_https_ota_handle_t h);
esp_err_t esp_https_ota_abort(esp_https_ota_handle_t h);
#endif
