/* The MIC profile the configuration page keeps for the knob's own station
 * (GitHub #31): GET and POST /api/flexprofile, for radio_web_endpoints() in
 * flex_client.c -- webcfg serves them behind the page's login. A name kept
 * on the knob and shown on the page; never sent to the radio. */
#ifndef FLEX_MIC_WEB_H
#define FLEX_MIC_WEB_H

#include <stddef.h>

#include "esp_http_server.h"

size_t flex_mic_web_endpoints(const httpd_uri_t **out);

#endif /* FLEX_MIC_WEB_H */
