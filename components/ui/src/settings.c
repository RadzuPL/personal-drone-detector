#include "ui_internal.h"
#include "hal.h"
#include "imu.h"

static uint8_t s_bright = 70;
static uint8_t s_sleep;   /* index into s_sleep_min */
static const uint8_t s_sleep_min[] = { 0, 1, 5, 15 };   /* 0 = never */
static uint8_t s_snd = 2;  /* index into s_snd_vol */
static const uint8_t s_snd_vol[] = { 0, 25, 55, 100 };

static const char *const s_net_names[NET_MODE_COUNT] = { "OFF", "CLIENT", "HOTSPOT" };

const char *settings_net_name(net_mode_t m)
{
    return (unsigned)m < NET_MODE_COUNT ? s_net_names[m] : "?";
}

void settings_load(void)
{
    uint8_t v;
    int theme = 0;
    if (hal_cfg_get_u8("theme", &v)) theme = v;
    if (hal_cfg_get_u8("bright", &v) && v >= 5 && v <= 100) s_bright = v;
    if (hal_cfg_get_u8("sleep", &v) && v < sizeof s_sleep_min) s_sleep = v;
    if (hal_cfg_get_u8("snd", &v) && v < sizeof s_snd_vol) s_snd = v;
    hal_sound_volume(s_snd_vol[s_snd]);
    g_state.demo_mode = hal_cfg_get_u8("demo", &v) ? v : true;   /* prop: demo on by default */
    g_state.rid_scan  = hal_cfg_get_u8("rid", &v) ? v : true;
    g_state.net_mode  = hal_cfg_get_u8("net", &v) && v < NET_MODE_COUNT ? (net_mode_t)v : NET_OFF;
    int32_t zr = 0, zp = 0, ze = 0;
    hal_cfg_get_i32("imu_zr", &zr);
    hal_cfg_get_i32("imu_zp", &zp);
    hal_cfg_get_i32("imu_ze", &ze);
    imu_set_zero(zr, zp, ze);
    /* sensor mount: one quarter turn clockwise on the Waveshare 2.8 (hardware test, v0.1.7) */
    imu_set_mount(hal_cfg_get_u8("imu_rot", &v) ? v : 1);
    ui_theme_apply(theme);
}

void settings_save_imu_zero(void)
{
    int32_t zr, zp, ze;
    imu_get_zero(&zr, &zp, &ze);
    hal_cfg_set_i32("imu_zr", zr);
    hal_cfg_set_i32("imu_zp", zp);
    hal_cfg_set_i32("imu_ze", ze);
}

void settings_set_theme(int index)
{
    ui_theme_apply(index);
    hal_cfg_set_u8("theme", (uint8_t)ui_theme_index());
}

void settings_set_brightness(uint8_t p)
{
    if (p < 5) p = 5;
    if (p > 100) p = 100;
    s_bright = p;
    hal_backlight_set(p);
    hal_cfg_set_u8("bright", p);
}

uint8_t settings_brightness(void) { return s_bright; }

void settings_set_demo(bool on)
{
    g_state.demo_mode = on;
    hal_cfg_set_u8("demo", on);
}

void settings_set_rid(bool on)
{
    g_state.rid_scan = on;
    hal_cfg_set_u8("rid", on);
}

void settings_set_net(net_mode_t m)
{
    g_state.net_mode = m;
    g_state.net_connected = false;
    hal_cfg_set_u8("net", (uint8_t)m);
    hal_net_set((int)m);
}

void settings_set_sleep(uint8_t idx)
{
    if (idx >= sizeof s_sleep_min) idx = 0;
    s_sleep = idx;
    hal_cfg_set_u8("sleep", idx);
}

uint8_t settings_sleep_index(void) { return s_sleep; }
uint32_t settings_sleep_ms(void) { return s_sleep_min[s_sleep] * 60000u; }

void settings_set_sound(uint8_t idx)
{
    if (idx >= sizeof s_snd_vol) idx = 0;
    s_snd = idx;
    hal_sound_volume(s_snd_vol[idx]);
    hal_cfg_set_u8("snd", idx);
}

uint8_t settings_sound_index(void) { return s_snd; }

void settings_toggle_mute(void)
{
    static uint8_t last = 2;   /* level to come back to */
    if (s_snd) {
        last = s_snd;
        settings_set_sound(0);
    } else {
        settings_set_sound(last);
    }
}

void settings_step_imu_mount(void)
{
    uint8_t q = (uint8_t)((imu_mount() + 1) & 3);
    imu_set_mount(q);
    hal_cfg_set_u8("imu_rot", q);
}
