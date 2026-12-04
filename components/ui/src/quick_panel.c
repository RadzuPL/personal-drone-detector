/*
 * Android-style pull-down panel: quick toggles, brightness, live info.
 * Lives on lv_layer_top() so it overlays any app. Position is driven by
 * gesture.c while the finger drags, then settles with an animation.
 */
#include <stdio.h>
#include "ui_internal.h"
#include "hal.h"
#include "clock.h"

extern const ui_app_t app_settings;

enum { QT_NET, QT_RID, QT_DEMO, QT_THEME, QT_SETTINGS, QT_SLEEP, QT_POWER, QT_SOUND, QT_COUNT };

static lv_obj_t *s_scrim, *s_panel, *s_slider, *s_info;
static lv_obj_t *s_tiles[QT_COUNT];
static lv_obj_t *s_tile_lbl[QT_COUNT];
static bool s_open;

static const char *const s_icons[QT_COUNT] = {
    LV_SYMBOL_WIFI, LV_SYMBOL_EYE_OPEN, LV_SYMBOL_SHUFFLE, LV_SYMBOL_IMAGE,
    LV_SYMBOL_SETTINGS, LV_SYMBOL_EYE_CLOSE, LV_SYMBOL_POWER, LV_SYMBOL_VOLUME_MAX,
};

bool qp_is_open(void) { return s_open; }

static void set_bottom(lv_coord_t bottom)
{
    if (bottom < 0) bottom = 0;
    if (bottom > UI_QP_H) bottom = UI_QP_H;
    lv_obj_set_y(s_panel, bottom - UI_QP_H);
    lv_obj_set_style_bg_opa(s_scrim, (lv_opa_t)(LV_OPA_70 * bottom / UI_QP_H), 0);
    if (bottom > 0) lv_obj_clear_flag(s_scrim, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_scrim, LV_OBJ_FLAG_HIDDEN);
}

static void anim_bottom(void *obj, int32_t v) { set_bottom((lv_coord_t)v); }

void qp_drag_to(lv_coord_t bottom_y)
{
    lv_anim_del(s_panel, NULL);
    if (!s_open) qp_sync();
    set_bottom(bottom_y);
}

void qp_settle(bool open)
{
    if (open && !s_open) qp_sync();
    s_open = open;
    lv_anim_del(s_panel, NULL);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_panel);
    lv_anim_set_exec_cb(&a, anim_bottom);
    lv_anim_set_values(&a, lv_obj_get_y(s_panel) + UI_QP_H, open ? UI_QP_H : 0);
    lv_anim_set_time(&a, 180);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
}

void ui_debug_open_quick_panel(bool open)
{
    qp_sync();
    s_open = open;
    set_bottom(open ? UI_QP_H : 0);
}

static lv_obj_t *s_clock;

static void info_update(lv_timer_t *t)
{
    if (!s_open) return;
    clock_tm_t ct;
    if (clock_local(&ct)) {
        ui_label_printf(s_clock, "%02u:%02u %02u.%02u", ct.hh, ct.mm, ct.day, ct.mon);
        lv_obj_align(s_clock, LV_ALIGN_RIGHT_MID, 0, -1);
    }
    char bat[16], acc[16];
    if (g_state.bat_mv > 0) snprintf(bat, sizeof bat, "%d.%02dV", g_state.bat_mv / 1000, (g_state.bat_mv % 1000) / 10);
    else snprintf(bat, sizeof bat, "--.--V");
    if (g_state.gps_hacc_m >= 0) snprintf(acc, sizeof acc, "%.1fm", (double)g_state.gps_hacc_m);
    else snprintf(acc, sizeof acc, "--");
    hal_net_info_t ni;
    hal_net_info(&ni);
    ui_label_printf(s_info, "BAT %-7s GPS %s %02uSAT\nACC %-7s DRONES %u\nNET %s %s",
                          bat, g_state.gps_fix >= 3 ? "3D" : g_state.gps_fix == 2 ? "2D" : "NO",
                          (unsigned)g_state.gps_sats_used, acc, (unsigned)g_state.drones_seen,
                          settings_net_name(g_state.net_mode),
                          g_state.net_mode == NET_OFF ? "" : ni.connected ? ni.ip : "...");
}

void qp_sync(void)
{
    lv_obj_t *on[] = { NULL, s_tiles[QT_RID], s_tiles[QT_DEMO] };
    bool st[] = { false, g_state.rid_scan, g_state.demo_mode };
    for (int i = 1; i < 3; i++) {
        if (st[i]) lv_obj_add_state(on[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(on[i], LV_STATE_CHECKED);
    }
    if (g_state.net_mode != NET_OFF) lv_obj_add_state(s_tiles[QT_NET], LV_STATE_CHECKED);
    else lv_obj_clear_state(s_tiles[QT_NET], LV_STATE_CHECKED);
    lv_label_set_text(s_tile_lbl[QT_NET], settings_net_name(g_state.net_mode));
    lv_label_set_text(s_tile_lbl[QT_THEME], ui_theme_name(ui_theme_index()));
    lv_slider_set_value(s_slider, settings_brightness(), LV_ANIM_OFF);
    bool muted = settings_sound_index() == 0;
    if (muted) lv_obj_clear_state(s_tiles[QT_SOUND], LV_STATE_CHECKED);
    else lv_obj_add_state(s_tiles[QT_SOUND], LV_STATE_CHECKED);
    lv_label_set_text(s_tile_lbl[QT_SOUND], muted ? "MUTED" : "SOUND");
    lv_label_set_text(lv_obj_get_child(s_tiles[QT_SOUND], 0), muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);
    info_update(NULL);
}

static void tile_cb(lv_event_t *e)
{
    int id = (int)(intptr_t)lv_event_get_user_data(e);
    switch (id) {
    case QT_NET:
        settings_set_net((net_mode_t)((g_state.net_mode + 1) % NET_MODE_COUNT));
        if (g_state.net_mode == NET_AP) {   /* the password is needed right now */
            hal_net_info_t ni;
            hal_net_info(&ni);
            char t[48];
            snprintf(t, sizeof t, "HOTSPOT PASS %s", ni.pass);
            shell_toast(t);
        } else {
            shell_toast(g_state.net_mode == NET_STA ? "WI-FI: CLIENT" : "WI-FI: OFF");
        }
        break;
    case QT_RID:
        settings_set_rid(!g_state.rid_scan);
        shell_toast(g_state.rid_scan ? "REMOTE-ID RX: ON" : "REMOTE-ID RX: OFF");
        break;
    case QT_DEMO:
        settings_set_demo(!g_state.demo_mode);
        shell_toast(g_state.demo_mode ? "DEMO TARGETS: ON" : "DEMO TARGETS: OFF");
        break;
    case QT_THEME:
        settings_set_theme(ui_theme_index() + 1);
        break;
    case QT_SETTINGS:
        qp_settle(false);
        for (int i = 0; i < ui_apps_n; i++)
            if (ui_apps[i] == &app_settings) shell_open_app(i, 0);
        return;
    case QT_SLEEP:
        qp_settle(false);
        ui_screen_sleep();
        return;
    case QT_POWER:
        shell_toast("HOLD TO POWER OFF");
        return;
    case QT_SOUND:
        settings_toggle_mute();
        shell_toast(settings_sound_index() ? "SOUND ON" : "ALL SOUNDS MUTED");
        break;
    }
    qp_sync();
}

static void power_hold_cb(lv_event_t *e)
{
    shell_toast("SHUTTING DOWN...");
    hal_power_off();
}

static void slider_cb(lv_event_t *e)
{
    settings_set_brightness((uint8_t)lv_slider_get_value(lv_event_get_target(e)));
}

static void scrim_cb(lv_event_t *e) { qp_settle(false); }

static lv_obj_t *qtile(lv_obj_t *parent, int id, const char *label)
{
    lv_obj_t *b = ui_btn(parent, NULL, tile_cb, (void *)(intptr_t)id);
    lv_obj_set_size(b, 50, 48);
    lv_obj_set_style_pad_all(b, 2, 0);
    lv_obj_t *g = lv_label_create(b);
    lv_obj_set_style_text_font(g, UI_FONT_BIG, 0);
    lv_label_set_text(g, s_icons[id]);
    lv_obj_align(g, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, label);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(l, 46);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -2);
    s_tiles[id] = b;
    s_tile_lbl[id] = l;
    return b;
}

void qp_create(void)
{
    lv_obj_t *top = lv_layer_top();

    s_scrim = ui_box(top);
    lv_obj_set_size(s_scrim, UI_W, UI_H);
    lv_obj_add_style(s_scrim, &ui_st_scrim, 0);
    lv_obj_add_flag(s_scrim, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_scrim, scrim_cb, LV_EVENT_CLICKED, NULL);

    s_panel = ui_box(top);
    lv_obj_set_size(s_panel, UI_W, UI_QP_H);
    lv_obj_add_style(s_panel, &ui_st_panel, 0);
    lv_obj_set_style_border_side(s_panel, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(s_panel, 2, 0);
    lv_obj_set_style_pad_all(s_panel, 6, 0);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);   /* don't leak taps to scrim */
    lv_obj_set_pos(s_panel, 0, -UI_QP_H);

    lv_obj_t *hdr = ui_header(s_panel, "QUICK ACCESS");
    lv_obj_set_pos(hdr, 0, 0);
    s_clock = ui_label(hdr, &ui_st_mono_sec, BRAND_VENDOR_SHORT);
    lv_obj_align(s_clock, LV_ALIGN_RIGHT_MID, 0, -1);

    lv_obj_t *grid = ui_box(s_panel);
    lv_obj_set_size(grid, UI_W - 12, 104);
    lv_obj_set_pos(grid, 0, 20);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, 6, 0);

    qtile(grid, QT_NET, "OFF");
    qtile(grid, QT_RID, "R-ID");
    qtile(grid, QT_DEMO, "DEMO");
    qtile(grid, QT_THEME, "THEME");
    qtile(grid, QT_SETTINGS, "SETUP");
    qtile(grid, QT_SLEEP, "SLEEP");
    lv_obj_t *pw = qtile(grid, QT_POWER, "POWER");
    lv_obj_add_event_cb(pw, power_hold_cb, LV_EVENT_LONG_PRESSED, NULL);
    qtile(grid, QT_SOUND, "SOUND");

    lv_obj_t *bl = lv_label_create(s_panel);
    lv_obj_set_style_text_font(bl, UI_FONT_BIG, 0);
    lv_obj_add_style(bl, &ui_st_accent, 0);
    lv_label_set_text(bl, LV_SYMBOL_EYE_OPEN);
    lv_obj_set_pos(bl, 0, 132);

    s_slider = lv_slider_create(s_panel);
    lv_obj_set_size(s_slider, UI_W - 12 - 40, 8);
    lv_obj_set_pos(s_slider, 34, 140);
    lv_slider_set_range(s_slider, 5, 100);
    lv_obj_add_event_cb(s_slider, slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_set_ext_click_area(s_slider, 12);

    s_info = ui_label(s_panel, &ui_st_mono, "");
    lv_obj_set_pos(s_info, 0, 162);
    lv_obj_set_style_text_line_space(s_info, 3, 0);

    lv_obj_t *handle = ui_box(s_panel);
    lv_obj_add_style(handle, &ui_st_fill_sec, 0);
    lv_obj_set_size(handle, 40, 3);
    lv_obj_align(handle, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_timer_create(info_update, 500, NULL);
}
