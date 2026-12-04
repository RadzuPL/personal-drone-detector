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
/* Networking (Wi-Fi client / hotspot + web config). Mode as net_mode_t. */
typedef struct {
    bool connected;
    char ip[16];
    char ssid[33];
    char pass[24];      /* hotspot password, empty in client mode */
    int8_t rssi;
    uint8_t clients;
} hal_net_info_t;
void hal_net_set(int mode);
void hal_net_info(hal_net_info_t *out);
/* True once after the web page changed settings in storage. */
bool hal_cfg_reload_pending(void);

/* Sound effects: id is snd_id_t (snd.h); volume 0 = mute. */
void hal_sound(int id);
void hal_sound_volume(uint8_t percent);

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
