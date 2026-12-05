/*
 * Shell: one LVGL screen holding the status bar, the launcher and the
 * currently open app. Apps are lists of pages; the shell owns page
 * switching (swipe left/right) and the home transition (swipe up).
 */
#include <stdio.h>
#include "ui_internal.h"
#include "hal.h"
#include "gnss.h"
#include "clock.h"

static lv_obj_t *s_scr;
static lv_obj_t *s_status_left, *s_status_right, *s_status_bat;
static lv_obj_t *s_launcher;
static lv_obj_t *s_app_view;        /* container of the open app       */
static lv_obj_t *s_page;            /* current page container          */
static lv_obj_t *s_dots;            /* page indicator                  */
static lv_obj_t *s_home_bar;        /* hint: swipe up for home         */
static lv_obj_t *s_toast;

static int s_app = -1;
static int s_page_idx;
static bool s_animating;

lv_obj_t *launcher_create(lv_obj_t *parent);   /* launcher.c */

lv_obj_t *shell_screen(void) { return s_scr; }
bool shell_in_app(void) { return s_app >= 0; }

/* ------------------------------------------------------------ status bar */

/* Mirror the GNSS snapshot into g_state (status bar, quick panel, apps). */
static void gnss_sync(void)
{
    gnss_data_t d;
    gnss_get(&d);
    g_state.gps_fix = d.fix;
    g_state.gps_sats_used = d.link ? d.sats_used : 0;
    g_state.gps_sats_view = d.link ? d.sats_view : 0;
    g_state.gps_hacc_m = !d.link || d.fix < 2 ? -1.0f
                       : d.hacc_m >= 0 ? d.hacc_m
                       : d.hdop > 0 ? d.hdop * 2.5f : -1.0f;   /* HDOP x UERE fallback */

    /* Wall clock, the RTC has no backup battery. Take UTC from GNSS once a
     * minute when the receiver has a date (that comes with the first decoded
     * satellite, well before a position fix). Before that, any fresh time of
     * day is used at once with the firmware build date standing in for the
     * date: only the DST choice depends on it. 00:00:00 without a date is
     * what some receivers print before they know anything, so skip it. */
    static uint32_t last_set;
    bool fresh = d.link && d.time_valid && d.time_age_ms < 3000;
    int64_t lag = fresh ? (d.time_age_ms + 500) / 1000 : 0;
    if (fresh && d.date_valid && d.year >= 2025 && d.year < 2080) {
        if (clock_source() != CLOCK_GNSS || lv_tick_elaps(last_set) > 60000) {
            last_set = lv_tick_get();
            clock_set_utc(clock_epoch_from(d.year, d.mon, d.day, d.hh, d.mm, d.ss) + lag, CLOCK_GNSS);
        }
    } else if (fresh && clock_source() == CLOCK_NONE && (d.hh | d.mm | d.ss)) {
        uint16_t y;
        uint8_t mon, day;
        clock_build_date(&y, &mon, &day);
        clock_set_utc(clock_epoch_from(y, mon, day, d.hh, d.mm, d.ss) + lag, CLOCK_GNSS_TOD);
    }
}

static void status_update(lv_timer_t *t)
{
    char left[40];
    gnss_sync();
    rid_service_tick();
    {
        hal_net_info_t ni;
        hal_net_info(&ni);
        g_state.net_connected = g_state.net_mode != NET_OFF && ni.connected;
        if (hal_cfg_reload_pending()) {   /* settings changed from the web page */
            settings_load();
            hal_backlight_set(settings_brightness());
            qp_sync();
            shell_toast("CONFIG FROM WEB");
        }
    }
    /* left: clock (always, "--:--" until RTC or GNSS gives a time), then where we are */
    clock_tm_t now;
    char hm[8] = "--:--";
    if (clock_local(&now)) snprintf(hm, sizeof hm, "%02u:%02u", now.hh, now.mm);
    const char *ctx = BRAND_OS_NAME;
    if (s_app >= 0) {
        const ui_app_t *a = ui_apps[s_app];
        ctx = a->page_count > 1 ? a->pages[s_page_idx] : a->name;
    }
    snprintf(left, sizeof left, "%s %s", hm, ctx);
    lv_label_set_text(s_status_left, left);

    /* right: icons, then the battery in a fixed-width slot so nothing moves */
    if (g_state.bat_pct >= 0) lv_label_set_text_fmt(s_status_bat, "%d%%", g_state.bat_pct);
    else lv_label_set_text(s_status_bat, "--%");
    lv_label_set_text_fmt(s_status_right, "%s%s %s%02u %s",
                          g_state.rid_scan ? LV_SYMBOL_EYE_OPEN " " : "",
                          g_state.net_mode != NET_OFF ? LV_SYMBOL_WIFI : "",
                          LV_SYMBOL_GPS, (unsigned)g_state.gps_sats_used,
                          g_state.usb_power ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_3);
}

static void status_create(void)
{
    lv_obj_t *bar = ui_box(s_scr);
    lv_obj_set_size(bar, UI_W, UI_STATUS_H);
    lv_obj_add_style(bar, &ui_st_panel, 0);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_style_pad_hor(bar, 4, 0);

    s_status_left = ui_label(bar, &ui_st_mono, "");
    lv_obj_align(s_status_left, LV_ALIGN_LEFT_MID, 0, 0);
    s_status_bat = ui_label(bar, &ui_st_text, "100%");
    lv_obj_set_style_text_font(s_status_bat, UI_FONT_SMALL, 0);
    lv_obj_set_style_text_align(s_status_bat, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_update_layout(s_status_bat);
    lv_obj_set_width(s_status_bat, lv_obj_get_width(s_status_bat));   /* widest text */
    lv_obj_align(s_status_bat, LV_ALIGN_RIGHT_MID, 0, 0);
    s_status_right = ui_label(bar, &ui_st_text, "");
    lv_obj_set_style_text_font(s_status_right, UI_FONT_SMALL, 0);
    /* right-anchored (re-aligned when its text changes), just left of the battery */
    lv_obj_align(s_status_right, LV_ALIGN_RIGHT_MID, -(lv_obj_get_width(s_status_bat) + 3), 0);

    /* Small notch hinting at the pull-down panel */
    lv_obj_t *notch = ui_box(bar);
    lv_obj_add_style(notch, &ui_st_fill_sec, 0);
    lv_obj_set_size(notch, 28, 2);
    lv_obj_align(notch, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_timer_create(status_update, 500, NULL);
    status_update(NULL);
}

/* ------------------------------------------------------------ page dots */

static void dots_update(void)
{
    lv_obj_clean(s_dots);
    if (s_app < 0 || ui_apps[s_app]->page_count < 2) return;
    for (int i = 0; i < ui_apps[s_app]->page_count; i++) {
        lv_obj_t *d = ui_box(s_dots);
        lv_obj_set_size(d, i == s_page_idx ? 14 : 6, 3);
        lv_obj_add_style(d, i == s_page_idx ? &ui_st_fill_sec : &ui_st_fill_dim, 0);
    }
}

/* ----------------------------------------------------------- app pages */

static lv_obj_t *page_new(lv_coord_t x)
{
    lv_obj_t *p = ui_box(s_app_view);
    lv_obj_set_size(p, UI_W, UI_CONTENT_H - 12);
    lv_obj_set_pos(p, x, 0);
    lv_obj_move_background(p);
    return p;
}

static void anim_x(void *obj, int32_t v) { lv_obj_set_x(obj, (lv_coord_t)v); }

static void anim_done_del(lv_anim_t *a)
{
    lv_obj_del(a->var);
    s_animating = false;
}

static void slide(lv_obj_t *obj, lv_coord_t from, lv_coord_t to, bool del_after)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, anim_x);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_time(&a, 220);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    if (del_after) lv_anim_set_ready_cb(&a, anim_done_del);
    lv_anim_start(&a);
}

void shell_page_step(int dir)
{
    if (s_app < 0 || s_animating) return;
    const ui_app_t *a = ui_apps[s_app];
    int next = s_page_idx + dir;
    if (next < 0 || next >= a->page_count) {
        /* Rubber-band nudge at the ends */
        slide(s_page, dir > 0 ? -18 : 18, 0, false);
        return;
    }
    s_animating = true;
    lv_obj_t *old = s_page;
    s_page = page_new(dir > 0 ? UI_W : -UI_W);
    a->build_page(s_page, (uint8_t)next);
    s_page_idx = next;
    slide(s_page, dir > 0 ? UI_W : -UI_W, 0, false);
    slide(old, 0, dir > 0 ? -UI_W : UI_W, true);
    dots_update();
    status_update(NULL);
}

static void app_tick(lv_timer_t *t)
{
    if (s_app >= 0 && ui_apps[s_app]->on_tick) ui_apps[s_app]->on_tick();
}

void shell_open_app(int index, int page)
{
    if (index < 0 || index >= ui_apps_n) return;
    if (s_app >= 0) shell_go_home();
    const ui_app_t *a = ui_apps[index];
    s_app = index;
    s_page_idx = (page >= 0 && page < a->page_count) ? page : 0;

    lv_obj_add_flag(s_launcher, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_app_view, LV_OBJ_FLAG_HIDDEN);
    s_page = page_new(0);
    if (a->on_enter) a->on_enter();
    a->build_page(s_page, (uint8_t)s_page_idx);
    lv_obj_fade_in(s_app_view, 160, 0);
    dots_update();
    status_update(NULL);
}

void shell_go_home(void)
{
    if (s_app < 0) return;
    const ui_app_t *a = ui_apps[s_app];
    if (a->on_leave) a->on_leave();
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(s_app_view); i++)
        lv_anim_del(lv_obj_get_child(s_app_view, i), NULL);   /* pending slides */
    s_animating = false;
    lv_obj_clean(s_app_view);
    lv_obj_add_flag(s_app_view, LV_OBJ_FLAG_HIDDEN);
    s_page = NULL;
    s_app = -1;
    dots_update();
    lv_obj_clear_flag(s_launcher, LV_OBJ_FLAG_HIDDEN);
    lv_obj_fade_in(s_launcher, 160, 0);
    status_update(NULL);
}

/* ---------------------------------------------------------------- toast */

void shell_toast(const char *text)
{
    lv_label_set_text(s_toast, text);
    lv_obj_clear_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_fade_in(s_toast, 120, 0);
    lv_obj_fade_out(s_toast, 300, 1400);
}

/* --------------------------------------------------------------- create */

void shell_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_scr);
    lv_obj_add_style(s_scr, &ui_st_screen, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *content = ui_box(s_scr);
    lv_obj_set_size(content, UI_W, UI_CONTENT_H);
    lv_obj_set_pos(content, 0, UI_CONTENT_Y);

    s_launcher = launcher_create(content);

    s_app_view = ui_box(content);
    lv_obj_set_size(s_app_view, UI_W, UI_CONTENT_H);
    lv_obj_add_flag(s_app_view, LV_OBJ_FLAG_HIDDEN);

    s_dots = ui_box(content);
    lv_obj_set_size(s_dots, UI_W, 8);
    lv_obj_align(s_dots, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_flex_flow(s_dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_dots, 4, 0);

    s_home_bar = ui_box(s_scr);
    lv_obj_add_style(s_home_bar, &ui_st_fill_dim, 0);
    lv_obj_set_size(s_home_bar, 64, 3);
    lv_obj_align(s_home_bar, LV_ALIGN_BOTTOM_MID, 0, -2);

    status_create();

    s_toast = ui_label(lv_layer_top(), &ui_st_mono_sec, "");
    lv_obj_add_style(s_toast, &ui_st_panel, 0);
    lv_obj_align(s_toast, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);

    lv_timer_create(app_tick, 100, NULL);
}

/* ---------------------------------------------------------- debug hooks */

void ui_debug_open_app(int index, int page)
{
    if (index < 0) shell_go_home();
    else shell_open_app(index, page);
}
int ui_app_count(void) { return ui_apps_n; }
