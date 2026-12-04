#include <stdio.h>
#include <string.h>
#include "hal.h"

static struct { char key[16]; int32_t v; } s_cfg[32];
static int s_n;
int sim_backlight = -1;

void hal_backlight_set(uint8_t p) { sim_backlight = p; }
int hal_battery_mv(void) { return 3870; }
void hal_power_off(void) { printf("[sim] power off\n"); }
void hal_rid_radio(bool on) { (void)on; }
int sim_sound_count[16], sim_sound_volume = -1;
void hal_sound(int id) { if (id >= 0 && id < 16) sim_sound_count[id]++; }
void hal_sound_volume(uint8_t p) { sim_sound_volume = p; }

/* network: pretend the link comes up immediately */
static int s_net;
void hal_net_set(int mode) { s_net = mode; }
void hal_net_info(hal_net_info_t *o)
{
    memset(o, 0, sizeof(*o));
    if (s_net == 1) { o->connected = true; strcpy(o->ip, "192.168.1.47"); strcpy(o->ssid, "HOMELAB"); o->rssi = -58; }
    if (s_net == 2) { o->connected = true; strcpy(o->ip, "192.168.4.1"); strcpy(o->ssid, "CPL-DD1-3F2A"); strcpy(o->pass, "k7pxq2mrwe"); o->clients = 1; }
}
int sim_cfg_reload;
bool hal_cfg_reload_pending(void) { bool r = sim_cfg_reload; sim_cfg_reload = 0; return r; }

bool hal_cfg_get_u8(const char *key, uint8_t *out)
{
    for (int i = 0; i < s_n; i++)
        if (!strcmp(s_cfg[i].key, key)) { *out = (uint8_t)s_cfg[i].v; return true; }
    return false;
}

void hal_cfg_set_u8(const char *key, uint8_t v)
{
    for (int i = 0; i < s_n; i++)
        if (!strcmp(s_cfg[i].key, key)) { s_cfg[i].v = v; return; }
    if (s_n < 32) { snprintf(s_cfg[s_n].key, sizeof s_cfg[s_n].key, "%s", key); s_cfg[s_n++].v = v; }
}

bool hal_cfg_get_i32(const char *key, int32_t *out)
{
    for (int i = 0; i < s_n; i++)
        if (!strcmp(s_cfg[i].key, key)) { *out = s_cfg[i].v; return true; }
    return false;
}

void hal_cfg_set_i32(const char *key, int32_t v)
{
    for (int i = 0; i < s_n; i++)
        if (!strcmp(s_cfg[i].key, key)) { s_cfg[i].v = v; return; }
    if (s_n < 32) { snprintf(s_cfg[s_n].key, sizeof s_cfg[s_n].key, "%s", key); s_cfg[s_n++].v = v; }
}
