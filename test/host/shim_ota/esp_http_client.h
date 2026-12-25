/* Host shim for the update harness: ESP-IDF's HTTP client as components/ota
 * calls it. What answers is a directory (src/ota_host.c). */
#ifndef SHIM_OTA_HTTP_CLIENT_H
#define SHIM_OTA_HTTP_CLIENT_H
#include <stdbool.h>
#include <stdint.h>
#include <esp_err.h>
#define ESP_ERR_HTTP_CONNECT 0x7002
#define ESP_ERR_HTTP_EAGAIN  0x7007
typedef struct esp_http_client *esp_http_client_handle_t;
typedef struct {
    const char *url;
    esp_err_t (*crt_bundle_attach)(void *conf);
    int         timeout_ms, buffer_size;
    bool        keep_alive_enable;
} esp_http_client_config_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *c);
esp_err_t esp_http_client_set_url(esp_http_client_handle_t h, const char *url);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h, const char *key, const char *value);
esp_err_t esp_http_client_open(esp_http_client_handle_t h, int write_len);
int64_t   esp_http_client_fetch_headers(esp_http_client_handle_t h);
int       esp_http_client_get_status_code(esp_http_client_handle_t h);
int64_t   esp_http_client_get_content_length(esp_http_client_handle_t h);
int       esp_http_client_read(esp_http_client_handle_t h, char *buf, int len);
int       esp_http_client_read_response(esp_http_client_handle_t h, char *buf, int len);
bool      esp_http_client_is_complete_data_received(esp_http_client_handle_t h);
bool      esp_http_client_is_persistent_connection(esp_http_client_handle_t h);
esp_err_t esp_http_client_close(esp_http_client_handle_t h);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h);
#endif
