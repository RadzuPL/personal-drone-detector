/*
 * Headless simulator: drives the real UI with a virtual 240x320 display,
 * writes PNG screenshots and runs scripted gesture tests.
 * Exit code != 0 if a test fails (used in CI).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "lvgl.h"
#include "ui.h"
#include "app_state.h"
#include "gnss.h"
#include "rid.h"
#include "imu.h"
#include "snd.h"
#include "clock.h"
#include <math.h>

#define UI_SIM_TABLE_Y (20 + 14 + 80 + 80 + 18 + 6)   /* status + radar + header + half row */

#define W 240
#define H 320

void boot_debug_freeze_at(uint32_t t_ms);
void sim_gnss_second(int t);
extern bool sim_gnss_searching;
static uint32_t sim_clock(void) { return lv_tick_get(); }
static int s_gnss_t;
static bool s_gnss_on = true;
static void gnss_timer(lv_timer_t *t) { if (s_gnss_on) sim_gnss_second(s_gnss_t++); }

/* IMU: flat with a slow wobble, or upright tilted by s_imu_edge degrees */
static int s_imu_mode;          /* 0 flat, 1 upright, 2 silent */
static float s_imu_edge = 12.5f;
static void imu_timer(lv_timer_t *t)
{
    const float d2r = 3.14159265f / 180;
    float k = lv_tick_get() / 1000.0f;
    if (s_imu_mode == 0) {
        float r = (2.4f + 0.3f * sinf(k)) * d2r, p = (-1.1f + 0.2f * cosf(k * 0.7f)) * d2r;
        imu_feed(-sinf(r), -sinf(p), cosf(r) * cosf(p));
    } else if (s_imu_mode == 1) {
        float e = s_imu_edge * d2r;
        imu_feed(-sinf(e), cosf(e), 0.02f);
    }
}
void settings_set_theme(int index);
bool qp_is_open(void);
bool shell_in_app(void);
void settings_set_demo(bool on);
void settings_set_net(net_mode_t mode);
extern int sim_cfg_reload;
bool hal_cfg_get_u8(const char *key, uint8_t *out);
void hal_cfg_set_u8(const char *key, uint8_t v);
int ui_theme_index(void);
void settings_set_sleep(uint8_t idx);
extern int sim_backlight;

static lv_color_t s_fb[W * H];
static const char *s_out = "out";
static int s_fail;
extern int sim_sound_count[16], sim_sound_volume;
static bool t_pressed;
static int16_t t_x, t_y;

static void flush_cb(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *p)
{
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) s_fb[y * W + x] = *p++;
    lv_disp_flush_ready(d);
}

static void read_cb(lv_indev_drv_t *d, lv_indev_data_t *data)
{
    data->point.x = t_x;
    data->point.y = t_y;
    data->state = t_pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    ui_input_feed(t_pressed, t_x, t_y);
}

static void run_ms(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 5) {
        lv_tick_inc(5);
        lv_timer_handler();
    }
}

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8];
    put32(hdr, len);
    memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t crc = crc32(0, hdr + 4, 4);
    if (len) crc = crc32(crc, data, len);
    uint8_t c[4];
    put32(c, crc);
    fwrite(c, 1, 4, f);
}

static void shot(const char *name)
{
    lv_refr_now(NULL);
    static uint8_t raw[H * (1 + W * 3)];
    uint8_t *q = raw;
    for (int y = 0; y < H; y++) {
        *q++ = 0;
        for (int x = 0; x < W; x++) {
            lv_color_t c = s_fb[y * W + x];
            uint32_t c32 = lv_color_to32(c);
            *q++ = (c32 >> 16) & 0xFF;
            *q++ = (c32 >> 8) & 0xFF;
            *q++ = c32 & 0xFF;
        }
    }
    uLongf zlen = compressBound(sizeof raw);
    uint8_t *z = malloc(zlen);
    if (!z) { fprintf(stderr, "out of memory\n"); exit(2); }
    int zr = compress2(z, &zlen, raw, sizeof raw, 9);
    if (zr != Z_OK) { fprintf(stderr, "zlib compress2 failed: %d\n", zr); exit(2); }
    char path[256];
    snprintf(path, sizeof path, "%s/%s.png", s_out, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    put32(ihdr, W); put32(ihdr + 4, H);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zlen);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(z);
    printf("  shot %s\n", path);
}

/* Drag from (x0,y0) to (x1,y1) over `ms`, then release. */
static void drag(int x0, int y0, int x1, int y1, int ms)
{
    t_x = x0; t_y = y0; t_pressed = true;
    run_ms(40);
    int steps = ms / 20;
    if (steps < 1) steps = 1;
    for (int i = 1; i <= steps; i++) {
        t_x = x0 + (x1 - x0) * i / steps;
        t_y = y0 + (y1 - y0) * i / steps;
        run_ms(20);
    }
    t_pressed = false;
    run_ms(400);
}

static void tap(int x, int y)
{
    t_x = x; t_y = y; t_pressed = true;
    run_ms(80);
    t_pressed = false;
    run_ms(300);
}

#define CHECK(cond, msg) do { if (cond) printf("  PASS %s\n", msg); \
    else { printf("  FAIL %s\n", msg); s_fail++; } } while (0)

int main(int argc, char **argv)
{
    if (argc > 1) s_out = argv[1];
    lv_init();
    static lv_disp_draw_buf_t buf;
    static lv_color_t b1[W * 40];
    lv_disp_draw_buf_init(&buf, b1, NULL, W * 40);
    static lv_disp_drv_t dd;
    lv_disp_drv_init(&dd);
    dd.hor_res = W; dd.ver_res = H; dd.flush_cb = flush_cb; dd.draw_buf = &buf;
    lv_disp_t *disp = lv_disp_drv_register(&dd);
    static lv_indev_drv_t id;
    lv_indev_drv_init(&id);
    id.type = LV_INDEV_TYPE_POINTER; id.read_cb = read_cb;
    lv_indev_drv_register(&id);

    /* fake live data: GNSS through the real NMEA parser, battery direct */
    gnss_set_clock(sim_clock);
    rid_set_clock(sim_clock);
    imu_set_clock(sim_clock);
    clock_set_ms_source(sim_clock);
    lv_timer_create(imu_timer, 20, NULL);
    lv_timer_create(gnss_timer, 1000, NULL);
    g_state.bat_mv = 3870; g_state.bat_pct = 72;

    ui_set_version("0.1.0-sim");
    ui_start(disp, false);

    printf("[boot]\n");
    run_ms(900);
    shot("01_boot_log");
    run_ms(800);  shot("02_boot_glitch");
    CHECK(clock_source() == CLOCK_GNSS_TOD, "time of day taken from the first GNSS frame, no date yet");
    run_ms(1200); shot("03_boot_logo");
    run_ms(1200); shot("04_home");
    CHECK(sim_sound_count[SND_GLITCH] == 1 && sim_sound_count[SND_BOOT] == 1, "boot plays glitch + chime once");
    CHECK(sim_sound_volume == 55, "default sound volume MID");

    printf("[gestures]\n");
    drag(120, 4, 120, 220, 300);
    CHECK(qp_is_open(), "pull-down from top opens quick panel");
    shot("05_quick_panel");
    drag(120, 200, 120, 40, 200);
    CHECK(!qp_is_open(), "drag up closes quick panel");

    tap(44, 70);                  /* first launcher tile */
    CHECK(shell_in_app(), "tap on tile opens app");
    CHECK(sim_sound_count[SND_CLICK] >= 1, "tile tap clicks");
    shot("06_app_drones_p1");
    drag(200, 160, 40, 160, 200);
    run_ms(300);
    shot("07_app_drones_p2");
    drag(40, 160, 200, 160, 200);
    run_ms(300);
    drag(120, 316, 120, 200, 200);
    CHECK(!shell_in_app(), "swipe up from bottom returns home");

    printf("[gnss]\n");
    int gi = 1;   /* GNSS is the second launcher entry */
    run_ms(2000);
    for (int pg = 0; pg < 4; pg++) {
        char n[32];
        ui_debug_open_app(gi, pg);
        run_ms(1200);
        snprintf(n, sizeof n, "30_gnss_p%d", pg);
        shot(n);
    }
    {
        gnss_data_t d;
        gnss_get(&d);
        CHECK(d.link && d.fix == 3 && d.sats_used == 8, "gnss feed parsed (3D, 8 used)");
        CHECK(d.trip_km > 0.01f, "trip distance accumulates");
        CHECK(g_state.gps_sats_used == 8, "status bar mirrors sats used");
    }
    s_gnss_on = false;
    run_ms(3500);
    ui_debug_open_app(gi, 0);
    run_ms(600);
    shot("31_gnss_nolink");
    {
        gnss_data_t d;
        gnss_get(&d);
        CHECK(!d.link, "gnss link times out without data");
    }
    s_gnss_on = true;
    sim_gnss_searching = true;          /* cold receiver indoors */
    ui_debug_open_app(gi, 1);
    run_ms(4500);
    shot("32_gnss_searching_signal");
    ui_debug_open_app(gi, 3);
    run_ms(600);
    shot("33_gnss_searching_pos");
    {
        gnss_data_t d;
        gnss_get(&d);
        CHECK(d.time_age_ms > 3000 && !strcmp(d.last_rmc, "$GPRMC,,V,,,,,,,,,,N*53"), "searching receiver: no fresh time, raw RMC kept");
    }
    sim_gnss_searching = false;
    run_ms(2500);
    ui_debug_open_app(-1, 0);

    printf("[drones]\n");
    ui_debug_open_app(0, 0);
    run_ms(3000);
    shot("40_drones_radar");
    CHECK(g_state.drones_seen == 4, "demo fleet: 4 active targets");
    CHECK(g_state.rid_scan, "receiver on by default");
    {
        uint32_t top0 = lv_obj_get_child_cnt(lv_layer_top());
        tap(60, UI_SIM_TABLE_Y);   /* first table row */
        run_ms(600);
        CHECK(lv_obj_get_child_cnt(lv_layer_top()) == top0 + 1, "tap on table row opens details");
        shot("41_drones_detail");
        drag(200, 160, 40, 160, 200);
        run_ms(300);
        CHECK(lv_obj_get_child_cnt(lv_layer_top()) == top0 + 1, "swipe on details does not switch page");
        tap(220, 36);              /* close button */
        run_ms(300);
        CHECK(lv_obj_get_child_cnt(lv_layer_top()) == top0, "close button closes details");
        ui_debug_drone_detail(3);
        run_ms(300);
        shot("42_drones_detail_emergency");
        ui_debug_open_app(0, 1);   /* leaving the page closes details too */
        CHECK(lv_obj_get_child_cnt(lv_layer_top()) == top0, "details closed on app switch");
    }
    run_ms(1200);
    shot("43_drones_log");
    ui_debug_open_app(0, 2);
    run_ms(2500);
    shot("44_drones_rx");
    s_gnss_on = false;                 /* receiver silent: no fix, SIM centre */
    run_ms(6000);
    ui_debug_open_app(0, 0);
    run_ms(1200);
    shot("45_drones_radar_nofix");
    s_gnss_on = true;
    run_ms(2500);
    settings_set_demo(false);
    run_ms(1200);
    CHECK(g_state.drones_seen == 0, "demo off removes demo targets");
    settings_set_demo(true);
    ui_debug_open_app(-1, 0);

    printf("[level]\n");
    {
        int li = 2;   /* LEVEL is the third launcher entry */
        ui_debug_open_app(li, 0);
        run_ms(1500);
        shot("50_level_bubble");
        imu_data_t d;
        imu_get(&d);
        CHECK(d.ok && d.roll_deg > 1.5f && d.roll_deg < 3.5f, "imu roll follows feed");
        ui_debug_open_app(li, 1);
        run_ms(800);
        shot("51_level_axes");
        s_imu_mode = 1;
        ui_debug_open_app(li, 2);
        run_ms(1500);
        shot("52_level_clino");
        imu_get(&d);
        CHECK(fabsf(d.edge_deg - 12.5f) < 0.3f, "inclinometer angle");
        s_imu_mode = 2;
        run_ms(800);
        shot("53_level_nosensor");
        imu_get(&d);
        CHECK(!d.ok, "imu goes stale without data");
        s_imu_mode = 0;
        ui_debug_open_app(-1, 0);
    }

    printf("[larp]\n");
    {
        ui_debug_open_app(3, 0);
        run_ms(400);
        shot("60_larp_copy_setup");
        ui_debug_larp_start(0, 20, 0);
        run_ms(8000);
        shot("61_larp_copy_run");
        ui_debug_larp_start(1, 30, 1);
        ui_debug_open_app(4, 0);
        run_ms(12000);
        shot("62_larp_decode_run");
        ui_debug_larp_start(2, 10, 0);
        ui_debug_open_app(5, 0);
        run_ms(7000);
        shot("63_larp_ice_run");
        ui_debug_open_app(3, 0);           /* copy finished in the background */
        run_ms(400);
        shot("64_larp_copy_done");
        ui_debug_open_app(4, 0);
        run_ms(19000);
        shot("65_larp_decode_fail");
        ui_debug_open_app(6, 0);
        int beats = sim_sound_count[SND_BEAT];
        run_ms(1500);
        shot("66a_biomon_off");
        CHECK(sim_sound_count[SND_BEAT] == beats, "biomonitor starts OFF (no patient), silent");
        ui_debug_biomon_mode(1);
        run_ms(3000);
        shot("66_biomon");
        CHECK(sim_sound_count[SND_BEAT] - beats >= 3, "biomonitor beeps on heartbeats");
        CHECK(sim_sound_count[SND_OK] >= 2 && sim_sound_count[SND_FAIL] >= 1, "LARP jobs sound OK / FAIL");
        ui_debug_open_app(-1, 0);
        run_ms(400);
        shot("67_home_all_apps");
    }

    printf("[net]\n");
    {
        int si = ui_app_count() - 1;
        settings_set_net(2);
        ui_debug_open_app(si, 1);
        run_ms(1200);
        shot("70_net_hotspot");
        CHECK(g_state.net_connected, "hotspot reported up");
        drag(120, 260, 120, 120, 300);   /* scroll down to the join QR */
        run_ms(600);
        shot("70b_net_hotspot_qr");
        settings_set_net(1);
        run_ms(1200);
        shot("71_net_client");
        ui_debug_open_quick_panel(true);
        run_ms(600);
        shot("72_net_quick_panel");
        ui_debug_open_quick_panel(false);
        /* web page wrote a new theme into storage */
        hal_cfg_set_u8("theme", 2);
        sim_cfg_reload = 1;
        run_ms(700);
        CHECK(ui_theme_index() == 2, "settings reloaded after web change");
        shot("73_net_web_reload");
        hal_cfg_set_u8("theme", 0);
        sim_cfg_reload = 1;
        settings_set_net(0);
        run_ms(700);
        ui_debug_open_app(-1, 0);
    }

    printf("[clock+sleep]\n");
    {
        CHECK(clock_source() == CLOCK_GNSS, "clock set from GNSS");
        ui_debug_open_app(-1, 0);
        run_ms(600);
        shot("80_home_clock");
        ui_debug_open_quick_panel(true);
        run_ms(600);
        shot("81_quick_panel_clock");
        ui_debug_open_quick_panel(false);
        settings_set_sleep(1);
        run_ms(61000);
        CHECK(sim_backlight == 0, "screen sleeps after 1 min idle");
        tap(120, 160);
        run_ms(200);
        CHECK(sim_backlight > 0, "touch wakes the screen");
        settings_set_sleep(0);
    }

    printf("[apps]\n");
    for (int a = 0; a < ui_app_count(); a++) {
        char n[32];
        snprintf(n, sizeof n, "10_app%d", a);
        ui_debug_open_app(a, 0);
        run_ms(400);
        shot(n);
    }
    ui_debug_open_app(ui_app_count() - 1, 2);   /* settings: about */
    run_ms(400);
    shot("11_settings_about");
    tap(120, 200);                     /* anywhere on the page: releases QR */
    run_ms(300);
    shot("12_settings_about_qr");
    CHECK(shell_in_app(), "about tap keeps the app open");
    tap(120, 200);
    run_ms(300);
    shot("13_settings_about_back");

    printf("[themes]\n");
    for (int t = 0; t < 5; t++) {
        char n[32];
        settings_set_theme(t);
        ui_debug_open_app(ui_app_count() - 1, 0);
        run_ms(400);
        snprintf(n, sizeof n, "20_theme%d_settings", t);
        shot(n);
        ui_debug_open_app(-1, 0);
        lv_obj_t *s = lv_scr_act(); (void)s;
    }
    settings_set_theme(1);
    ui_debug_open_quick_panel(false);
    drag(120, 300, 120, 100, 150);   /* go home */
    run_ms(400);
    shot("21_theme_hazard_home");
    settings_set_theme(2);
    run_ms(100);
    shot("22_theme_terminal_home");

    printf("%s (%d failures)\n", s_fail ? "FAILED" : "OK", s_fail);
    return s_fail ? 1 : 0;
}
