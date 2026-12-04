/*
 * Hardware abstraction used by the UI. Implemented by main/hal_esp.c on the
 * device and by sim/hal_sim.c on the desktop simulator.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void hal_backlight_set(uint8_t percent);
int  hal_battery_mv(void);            /* -1 = unknown */
void hal_power_off(void);
/* Remote ID receiver radios (Wi-Fi promiscuous + BLE scan) on/off. */
void hal_rid_radio(bool on);

/* Persistent settings (NVS on device). Return false if key is missing. */
bool hal_cfg_get_u8(const char *key, uint8_t *out);
void hal_cfg_set_u8(const char *key, uint8_t value);
bool hal_cfg_get_i32(const char *key, int32_t *out);
void hal_cfg_set_i32(const char *key, int32_t value);

#ifdef __cplusplus
}
#endif
