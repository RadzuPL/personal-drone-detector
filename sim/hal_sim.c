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
