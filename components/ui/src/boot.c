/*
 * Boot sequence (~3.5 s, tap to skip):
 *   1. fake POST log typed line by line
 *   2. Cyberpol emblem materialises with an RGB-split glitch
 *   3. wordmark + tagline, progress bar with subsystem names
 *   4. fade to the shell
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_internal.h"

#define TICK_MS     40
#define T_LOG_END   1400
#define T_GLITCH    1500
#define T_WORDS     2100
#define T_BAR       2300
#define T_DONE      3600

static const char *const s_log[] = {   /* max 29 chars (unscii 8px, 240px) */
    BRAND_OS_NAME " BOOTROM r2.31",
    "CPU XTENSA LX7x2 240M ... OK",
    "PSRAM 8M OCTAL .......... OK",
    "FLASH 16M ............... OK",
    "LCD ST7789T 240x320 ..... OK",
    "TOUCH CST3xx ............ OK",
    "IMU QMI8658 ............. OK",
    "RF 2.4G WIFI/BLE ........ OK",
    "GNSS UART1 9600 ....... LINK",
    "REMOTE-ID DECODER ..... LOAD",
    "ICE COUNTERMEASURES .. ARMED",
};
#define LOG_N ((int)(sizeof(s_log) / sizeof(s_log[0])))

static const char *const s_stage[] = {
    "MOUNTING RF ARRAY", "SYNCING GNSS EPHEMERIS", "LOADING THREAT DB", "CALIBRATING IMU", "READY",
};

static struct {
    lv_obj_t *scr, *next, *log, *emblem, *ghost, *words, *tag, *bar, *stage, *ver;
    lv_timer_t *tmr;
    uint32_t t;
    int log_shown;
    bool done;
} B;

static void finish(void)
{
    if (B.done) return;
    B.done = true;
    lv_timer_del(B.tmr);
    lv_scr_load_anim(B.next, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, true);
}

static void skip_cb(lv_event_t *e) { finish(); }

static void step(lv_timer_t *tm)
{
    B.t += TICK_MS;

    /* 1. POST log */
    int want = (int)(B.t / (T_LOG_END / LOG_N));
    if (want > LOG_N) want = LOG_N;
    if (B.t < T_LOG_END && want != B.log_shown) {
        B.log_shown = want;
        char buf[512] = "";
        for (int i = 0; i < want; i++) {
            strncat(buf, s_log[i], sizeof(buf) - strlen(buf) - 2);
            strcat(buf, "\n");
        }
        if ((B.t / 120) & 1) strcat(buf, "_");
        lv_label_set_text(B.log, buf);
    }
    if (B.t >= T_LOG_END && !lv_obj_has_flag(B.log, LV_OBJ_FLAG_HIDDEN)) lv_obj_add_flag(B.log, LV_OBJ_FLAG_HIDDEN);

    /* 2. emblem glitch-in */
    if (B.t >= T_GLITCH && B.t < T_WORDS) {
        if (lv_obj_has_flag(B.emblem, LV_OBJ_FLAG_HIDDEN)) ui_sfx(SND_GLITCH);
        lv_obj_clear_flag(B.emblem, LV_OBJ_FLAG_HIDDEN);
        bool g = (rand() % 3) != 0;
        lv_obj_set_x(B.emblem, g ? (rand() % 13) - 6 : 0);
        if (g) lv_obj_clear_flag(B.ghost, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(B.ghost, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(B.ghost, (rand() % 9) - 4 + 5);
        lv_obj_set_style_opa(B.emblem, g ? LV_OPA_60 + rand() % 100 : LV_OPA_COVER, 0);
    } else if (B.t >= T_WORDS && !lv_obj_has_flag(B.ghost, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_add_flag(B.ghost, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_x(B.emblem, 0);
        lv_obj_set_style_opa(B.emblem, LV_OPA_COVER, 0);
    }

    /* 3. wordmark + bar */
    if (B.t >= T_WORDS && lv_obj_has_flag(B.words, LV_OBJ_FLAG_HIDDEN)) {
        ui_sfx(SND_BOOT);
        lv_obj_clear_flag(B.words, LV_OBJ_FLAG_HIDDEN);
        lv_obj_fade_in(B.words, 250, 0);
        lv_obj_clear_flag(B.tag, LV_OBJ_FLAG_HIDDEN);
        lv_obj_fade_in(B.tag, 250, 100);
    }
    if (B.t >= T_BAR) {
        lv_obj_clear_flag(B.bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(B.stage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(B.ver, LV_OBJ_FLAG_HIDDEN);
        int pct = (int)((B.t - T_BAR) * 100 / (T_DONE - T_BAR - 200));
        if (pct > 100) pct = 100;
        lv_bar_set_value(B.bar, pct, LV_ANIM_OFF);
        int si = pct * 4 / 100;
        lv_label_set_text(B.stage, s_stage[si]);
    }
    if (B.t >= T_DONE) finish();
}

void boot_run(lv_obj_t *next)
{
    memset(&B, 0, sizeof B);
    B.next = next;
    B.scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(B.scr);
    lv_obj_add_style(B.scr, &ui_st_screen, 0);
    lv_obj_clear_flag(B.scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(B.scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(B.scr, skip_cb, LV_EVENT_CLICKED, NULL);

    B.log = ui_label(B.scr, &ui_st_mono, "");
    lv_obj_set_pos(B.log, 6, 8);
    lv_obj_set_style_text_line_space(B.log, 4, 0);

    B.ghost = brand_logo_create(B.scr, 96);
    lv_obj_remove_style(B.ghost, &ui_st_img_pri, 0);
    lv_obj_add_style(B.ghost, &ui_st_img_sec, 0);
    lv_obj_set_style_opa(B.ghost, LV_OPA_50, 0);
    lv_obj_align(B.ghost, LV_ALIGN_TOP_MID, 5, 34);
    lv_obj_add_flag(B.ghost, LV_OBJ_FLAG_HIDDEN);

    B.emblem = brand_logo_create(B.scr, 96);
    lv_obj_align(B.emblem, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(B.emblem, LV_OBJ_FLAG_HIDDEN);

    B.words = brand_wordmark_create(B.scr);
    lv_obj_align(B.words, LV_ALIGN_TOP_MID, 0, 142);
    lv_obj_add_flag(B.words, LV_OBJ_FLAG_HIDDEN);

    B.tag = ui_label(B.scr, &ui_st_mono_sec, BRAND_TAGLINE);
    lv_obj_align(B.tag, LV_ALIGN_TOP_MID, 0, 246);
    lv_obj_add_flag(B.tag, LV_OBJ_FLAG_HIDDEN);

    B.bar = lv_bar_create(B.scr);
    lv_obj_remove_style_all(B.bar);
    lv_obj_add_style(B.bar, &ui_st_frame, 0);
    lv_obj_add_style(B.bar, &ui_st_fill_pri, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(B.bar, 2, 0);
    lv_obj_set_size(B.bar, 180, 10);
    lv_obj_align(B.bar, LV_ALIGN_TOP_MID, 0, 266);
    lv_obj_add_flag(B.bar, LV_OBJ_FLAG_HIDDEN);

    B.stage = ui_label(B.scr, &ui_st_mono_dim, "");
    lv_obj_align(B.stage, LV_ALIGN_TOP_MID, 0, 282);
    lv_obj_add_flag(B.stage, LV_OBJ_FLAG_HIDDEN);

    B.ver = ui_label(B.scr, &ui_st_mono_dim, NULL);
    lv_label_set_text_fmt(B.ver, "FW %s // (C)2077 " BRAND_VENDOR_SHORT, ui_version());
    lv_obj_align(B.ver, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_add_flag(B.ver, LV_OBJ_FLAG_HIDDEN);

    lv_scr_load(B.scr);
    B.tmr = lv_timer_create(step, TICK_MS, NULL);
}

/* Simulator helper: jump the boot animation to time t_ms and stop. */
void boot_debug_freeze_at(uint32_t t_ms)
{
    while (B.t + TICK_MS <= t_ms && !B.done) step(B.tmr);
    if (!B.done) lv_timer_pause(B.tmr);
}
