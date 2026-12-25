# MicroLink in the VFO Knob

MicroLink 2.3.0 (https://github.com/CamM2325/microlink, tag v2.3.0, commit
b454b16, MIT; its WireGuard is wireguard-lwip, BSD-3-Clause), an unofficial
Tailscale-compatible client. No firmware uses it today: the project's
`CMakeLists.txt` leaves it out of every build. It is kept, with what was
learnt running it on a knob, for a firmware that needs a tailnet (see
[A firmware that uses it](#a-firmware-that-uses-it)). Copied from
`components/microlink` of that tag, with these changes:

- **Keys:** `src/microlink.c` keeps no keys in NVS. The machine, WireGuard and
  DISCO private keys come from `microlink_keys_load()` and go to
  `microlink_keys_save()` (weak; the firmware keeps them in its settings store
  on the SD card), and the public keys are derived from them.
  `microlink_factory_reset()` calls `microlink_keys_erase()` and opens no NVS
  namespace.
- **No peer cache:** `src/ml_peer_nvs.c` is replaced by `src/ml_peer_nvs_none.c`,
  which keeps nothing. The knob's NVS is small and shared.
- **Task stacks in PSRAM:** the four tasks are created with
  `xTaskCreatePinnedToCoreWithCaps(..., MALLOC_CAP_SPIRAM)` and leave with
  `vTaskDeleteWithCaps()`. None of them touches flash.
- `idf_component.yml` left out (ESP-IDF 5.5 has cJSON as `json`).
- `CONFIG_ML_OTA_ROLLBACK` has to be off in the firmware's settings:
  `ml_ota.c` reads the OTA state from flash, which a task with its stack in
  PSRAM may not do (it asserted in `microlink_start` on the first knob,
  2026-11-20). Anything
  new MicroLink does with flash (NVS, partitions, OTA) needs the same care:
  `xtensa-esp32s3-elf-nm -u` on every object under the build's
  `esp-idf/microlink` (wireguard_lwip's included) lists what they call.
- `components/wireguard_lwip/src/wireguard-platform-esp32.c`: the handshake
  timestamp floor goes through the weak hooks `microlink_ts_floor_load` /
  `microlink_ts_floor_save` (the application's settings store) in place of
  NVS namespace `ml_wg`, which the wg_mgr task wrote from its PSRAM stack:
  the second assert on the first knob, at its first WireGuard handshake.
- `CMakeLists.txt`: `ml_peer_nvs_none.c` in place of `ml_peer_nvs.c`, and
  stringop/format truncation warnings not errors (the project's `-Werror`).

To update: copy the new tag's `components/microlink` over this one and make
the same changes again.

## A firmware that uses it

In the project's `CMakeLists.txt`, leave `microlink` out of
`EXCLUDE_COMPONENTS` for that `VFO_RADIO` only, name it in its client's
`REQUIRES`, and give its `sdkconfig.<radio>` these, as the first knob on a
tailnet ran them:

```
# MicroLink's own rollback reads the OTA state from flash on the tasks whose
# stacks are in PSRAM -- an assert at Tailscale's start -- and would roll the
# knob back whenever the tailnet is out of reach. The knob confirms an image
# itself.
CONFIG_ML_OTA_ROLLBACK=n
# Tailscale's home DERP region: 14 is Amsterdam.
CONFIG_ML_DERP_REGION=14
# Its logs at warnings: every TCP request through the tunnel would otherwise
# log three lines.
CONFIG_ML_LOG_LEVEL_WARN=y
# No subnet router, no configuration page, no cellular.
CONFIG_ML_SUBNET_ROUTER=n
CONFIG_ML_ENABLE_CONFIG_HTTPD=n
CONFIG_ML_ENABLE_CELLULAR=n
CONFIG_ML_ENABLE_NET_SWITCH=n
# A home tailnet: a few peers. The map's buffers, in PSRAM, smaller than the
# defaults' half a megabyte each.
CONFIG_ML_MAX_PEERS=16
CONFIG_ML_H2_BUFFER_SIZE_KB=128
CONFIG_ML_JSON_BUFFER_SIZE_KB=128
# AES in software, as in the other firmwares: the engine's DMA takes its
# bounce buffers from internal RAM.
CONFIG_MBEDTLS_HARDWARE_AES=n
# MicroLink's sockets (control, DERP, DISCO, STUN) beside the client's own,
# the web page's and the log's.
CONFIG_LWIP_MAX_SOCKETS=20
```
