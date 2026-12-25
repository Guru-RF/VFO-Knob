/* Host shim for the icom harness: RTC memory as a section of its own, which
 * icom_host.c keeps in a file -- a restart of the knob leaves it as it was,
 * a power-off leaves rubbish (the shared shim/esp_attr.h has none). */
#ifndef SHIM_ICOM_ESP_ATTR_H
#define SHIM_ICOM_ESP_ATTR_H
#define EXT_RAM_BSS_ATTR
#define RTC_NOINIT_ATTR __attribute__((section("rtc_noinit")))
#endif
