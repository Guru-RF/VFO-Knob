/* Host shim for the update harness: the update slot, in RAM, checked at its
 * end by a stand-in for the signature (src/ota_host.c). */
#ifndef SHIM_OTA_OPS_H
#define SHIM_OTA_OPS_H
#include <esp_app_desc.h>
#include <esp_err.h>
#define OTA_WITH_SEQUENTIAL_WRITES  0xfffffffeu
#define ESP_ERR_OTA_VALIDATE_FAILED 0x1503
typedef uint32_t esp_ota_handle_t;
typedef struct { const char *label; size_t size; } esp_partition_t;
typedef enum { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID } esp_ota_img_states_t;
const esp_partition_t *esp_ota_get_running_partition(void);
const esp_partition_t *esp_ota_get_boot_partition(void);
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from);
esp_err_t esp_ota_begin(const esp_partition_t *p, size_t size, esp_ota_handle_t *out);
esp_err_t esp_ota_write(esp_ota_handle_t h, const void *data, size_t n);
esp_err_t esp_ota_end(esp_ota_handle_t h);
esp_err_t esp_ota_abort(esp_ota_handle_t h);
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p);
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *out);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *out);
esp_err_t esp_partition_read(const esp_partition_t *p, size_t at, void *out, size_t n);
#endif
