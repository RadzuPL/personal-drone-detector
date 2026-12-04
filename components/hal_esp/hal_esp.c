/* hal.h on the real board: backlight / battery / power via ws_bsp, settings in NVS. */
#include "hal.h"
#include "bsp_board.h"
#include "rid.h"
#include "net.h"
#include "snd.h"
#include <string.h>
#include "nvs.h"

static nvs_handle_t s_nvs;

static bool nvs_ready(void)
{
    if (s_nvs) return true;
    return nvs_open("ui", NVS_READWRITE, &s_nvs) == ESP_OK;
}

void hal_backlight_set(uint8_t p) { bsp_backlight_set(p); }
int hal_battery_mv(void) { return bsp_battery_mv(); }
void hal_power_off(void) { bsp_power_off(); }
void hal_rid_radio(bool on) { rid_radio_enable(on); }
void hal_sound(int id) { snd_play((snd_id_t)id); }
void hal_sound_volume(uint8_t p) { snd_set_volume(p); }

bool hal_cfg_get_u8(const char *key, uint8_t *out)
{
    return nvs_ready() && nvs_get_u8(s_nvs, key, out) == ESP_OK;
}

void hal_cfg_set_u8(const char *key, uint8_t v)
{
    uint8_t cur;
    if (!nvs_ready()) return;
    if (nvs_get_u8(s_nvs, key, &cur) == ESP_OK && cur == v) return;   /* spare the flash */
    nvs_set_u8(s_nvs, key, v);
    nvs_commit(s_nvs);
}

bool hal_cfg_get_i32(const char *key, int32_t *out)
{
    return nvs_ready() && nvs_get_i32(s_nvs, key, out) == ESP_OK;
}

void hal_cfg_set_i32(const char *key, int32_t v)
{
    int32_t cur;
    if (!nvs_ready()) return;
    if (nvs_get_i32(s_nvs, key, &cur) == ESP_OK && cur == v) return;
    nvs_set_i32(s_nvs, key, v);
    nvs_commit(s_nvs);
}

void hal_net_set(int mode) { net_set_mode((net_mode_e)mode); }

void hal_net_info(hal_net_info_t *o)
{
    net_info_t n;
    net_get_info(&n);
    memset(o, 0, sizeof(*o));
    o->connected = n.connected;
    memcpy(o->ip, n.ip, sizeof o->ip);
    memcpy(o->ssid, n.ssid, sizeof o->ssid);
    memcpy(o->pass, n.pass, sizeof o->pass);
    o->rssi = n.rssi;
    o->clients = n.clients;
}

bool hal_cfg_reload_pending(void) { return net_take_cfg_dirty(); }
