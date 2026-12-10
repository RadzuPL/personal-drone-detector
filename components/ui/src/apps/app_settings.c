#include <stdio.h>
#include <string.h>
#include "../ui_internal.h"
#include "../brand/brand.h"
#include "hal.h"

static const char *const pages[] = { "DISPLAY", "RADIO", "ABOUT" };

/* ---- DISPLAY: brightness + theme -------------------------------------- */
static lv_obj_t *s_theme_btns[8];

static void bright_cb(lv_event_t *e)
{
    settings_set_brightness((uint8_t)lv_slider_get_value(lv_event_get_target(e)));
}

static void theme_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    settings_set_theme(idx);
    for (int i = 0; i < ui_theme_count() && i < 8; i++) {
        if (i == idx) lv_obj_add_state(s_theme_btns[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(s_theme_btns[i], LV_STATE_CHECKED);
    }
}

static lv_obj_t *s_sleep_btns[4];

static void sleep_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    settings_set_sleep((uint8_t)idx);
    for (int i = 0; i < 4; i++) {
        if (i == idx) lv_obj_add_state(s_sleep_btns[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(s_sleep_btns[i], LV_STATE_CHECKED);
    }
}

static lv_obj_t *s_snd_btns[4];

static void snd_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    settings_set_sound((uint8_t)idx);
    for (int i = 0; i < 4; i++) {
        if (i == idx) lv_obj_add_state(s_snd_btns[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(s_snd_btns[i], LV_STATE_CHECKED);
    }
}

static void build_display(lv_obj_t *p)
{
    ui_header(p, "BRIGHTNESS");
    lv_obj_t *s = lv_slider_create(p);
    lv_obj_set_size(s, LV_PCT(90), 8);
    lv_slider_set_range(s, 5, 100);
    lv_slider_set_value(s, settings_brightness(), LV_ANIM_OFF);
    lv_obj_add_event_cb(s, bright_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_set_ext_click_area(s, 12);

    ui_header(p, "AUTO SCREEN OFF");
    lv_obj_t *row = ui_box(p);
    lv_obj_set_size(row, LV_PCT(100), 26);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    static const char *const sn[] = { "NEVER", "1M", "5M", "15M" };
    for (int i = 0; i < 4; i++) {
        s_sleep_btns[i] = ui_btn(row, sn[i], sleep_cb, (void *)(intptr_t)i);
        lv_obj_set_size(s_sleep_btns[i], 52, 24);
        if (i == settings_sleep_index()) lv_obj_add_state(s_sleep_btns[i], LV_STATE_CHECKED);
    }

    ui_header(p, "SOUND");
    row = ui_box(p);
    lv_obj_set_size(row, LV_PCT(100), 26);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    static const char *const vn[] = { "MUTE", "LOW", "MID", "HIGH" };
    for (int i = 0; i < 4; i++) {
        s_snd_btns[i] = ui_btn(row, vn[i], snd_cb, (void *)(intptr_t)i);
        lv_obj_set_size(s_snd_btns[i], 52, 24);
        if (i == settings_sound_index()) lv_obj_add_state(s_snd_btns[i], LV_STATE_CHECKED);
    }

    ui_header(p, "COLOUR SCHEME");
    for (int i = 0; i < ui_theme_count() && i < 8; i++) {
        const ui_palette_t *pal = ui_pal_at(i);
        lv_obj_t *b = ui_btn(p, NULL, theme_cb, (void *)(intptr_t)i);
        lv_obj_set_size(b, LV_PCT(100), 26);
        s_theme_btns[i] = b;
        if (i == ui_theme_index()) lv_obj_add_state(b, LV_STATE_CHECKED);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, pal->name);
        lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
        /* swatches show the palette itself, so they are the one place
         * where colours are set locally on purpose */
        for (int k = 0; k < 2; k++) {
            lv_obj_t *sw = ui_box(b);
            lv_obj_set_size(sw, 14, 14);
            lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(sw, k ? pal->secondary : pal->primary, 0);
            lv_obj_set_style_border_width(sw, 1, 0);
            lv_obj_set_style_border_color(sw, pal->bg, 0);
            lv_obj_align(sw, LV_ALIGN_RIGHT_MID, k ? -4 : -22, 0);
        }
    }
}

/* ---- RADIO ------------------------------------------------------------ */
static lv_obj_t *s_rid, *s_demo, *s_net[NET_MODE_COUNT], *s_netinfo, *s_qr_box, *s_qr;
static char s_qr_text[96];

/* Wi-Fi join QR (standard WIFI: URI) for the hotspot; black on white for any camera */
static void qr_update(const hal_net_info_t *ni)
{
    if (!s_qr_box) return;
    if (g_state.net_mode != NET_AP || !ni->ssid[0]) {
        lv_obj_add_flag(s_qr_box, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    char t[sizeof s_qr_text];
    snprintf(t, sizeof t, "WIFI:T:WPA;S:%s;P:%s;;", ni->ssid, ni->pass);
    if (strcmp(t, s_qr_text)) {
        snprintf(s_qr_text, sizeof s_qr_text, "%s", t);
        lv_qrcode_update(s_qr, s_qr_text, (uint32_t)strlen(s_qr_text));
    }
    lv_obj_clear_flag(s_qr_box, LV_OBJ_FLAG_HIDDEN);
}

static void netinfo_del(lv_event_t *e) { s_netinfo = NULL; s_qr_box = s_qr = NULL; s_qr_text[0] = 0; }

static void netinfo_update(void)
{
    if (!s_netinfo) return;
    hal_net_info_t ni;
    hal_net_info(&ni);
    qr_update(&ni);
    switch (g_state.net_mode) {
    case NET_STA:
        if (!ni.ssid[0]) lv_label_set_text(s_netinfo, "NO NETWORK SET\nUSE HOTSPOT + WEB PAGE");
        else if (ni.connected) ui_label_printf(s_netinfo, "SSID %s\nIP   %s\nRSSI %d DBM\nWEB  http://%s", ni.ssid, ni.ip, ni.rssi, ni.ip);
        else ui_label_printf(s_netinfo, "SSID %s\nCONNECTING...", ni.ssid);
        break;
    case NET_AP:
        ui_label_printf(s_netinfo, "SSID %s\nPASS %s\nWEB  http://%s\nUSERS %u", ni.ssid, ni.pass,
                        ni.ip[0] ? ni.ip : "192.168.4.1", ni.clients);
        break;
    default:
        lv_label_set_text(s_netinfo, "WI-FI OFF");
        break;
    }
}

static void radio_sync(void)
{
    if (g_state.rid_scan) lv_obj_add_state(s_rid, LV_STATE_CHECKED); else lv_obj_clear_state(s_rid, LV_STATE_CHECKED);
    if (g_state.demo_mode) lv_obj_add_state(s_demo, LV_STATE_CHECKED); else lv_obj_clear_state(s_demo, LV_STATE_CHECKED);
    for (int i = 0; i < NET_MODE_COUNT; i++) {
        if (i == (int)g_state.net_mode) lv_obj_add_state(s_net[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(s_net[i], LV_STATE_CHECKED);
    }
}

static void rid_cb(lv_event_t *e) { settings_set_rid(!g_state.rid_scan); radio_sync(); }
static void demo_cb(lv_event_t *e) { settings_set_demo(!g_state.demo_mode); radio_sync(); }
static void net_cb(lv_event_t *e)
{
    settings_set_net((net_mode_t)(intptr_t)lv_event_get_user_data(e));
    radio_sync();
    netinfo_update();
}

static void build_radio(lv_obj_t *p)
{
    ui_header(p, "DRONE RECEIVER");
    s_rid = ui_btn(p, "REMOTE-ID RX (WIFI+BLE)", rid_cb, NULL);
    lv_obj_set_size(s_rid, LV_PCT(100), 28);
    s_demo = ui_btn(p, "SIM TARGETS (LARP)", demo_cb, NULL);
    lv_obj_set_size(s_demo, LV_PCT(100), 28);

    ui_header(p, "NETWORK");
    lv_obj_t *row = ui_box(p);
    lv_obj_set_size(row, LV_PCT(100), 28);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < NET_MODE_COUNT; i++) {
        s_net[i] = ui_btn(row, settings_net_name((net_mode_t)i), net_cb, (void *)(intptr_t)i);
        lv_obj_set_size(s_net[i], 70, 26);
    }
    s_netinfo = ui_label(p, &ui_st_mono, "");
    lv_obj_set_style_text_line_space(s_netinfo, 3, 0);

    s_qr_box = ui_box(p);   /* white quiet zone around the code */
    lv_obj_set_size(s_qr_box, 112, 112);
    lv_obj_set_style_bg_color(s_qr_box, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(s_qr_box, LV_OPA_COVER, 0);
    s_qr = lv_qrcode_create(s_qr_box, 96, lv_color_black(), lv_color_white());
    lv_obj_center(s_qr);
    lv_obj_add_flag(s_qr_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t *n = ui_label(p, &ui_st_dim, "HOTSPOT: scan the code (or type SSID + PASS) and open the address above to set the "
                                          "client network, theme and firmware. While a link is up the "
                                          "drone receiver stays on its Wi-Fi channel.");
    lv_obj_set_width(n, LV_PCT(100));
    lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(n, UI_FONT_SMALL, 0);
    lv_obj_add_event_cb(s_netinfo, netinfo_del, LV_EVENT_DELETE, NULL);
    radio_sync();
    netinfo_update();
}

/* ---- ABOUT ------------------------------------------------------------ */
/* Tap anywhere on the page: swap the info for a QR code to the firmware
 * releases, tap again to come back. */
static lv_obj_t *s_about_info, *s_about_qr;

static void about_del(lv_event_t *e) { s_about_info = s_about_qr = NULL; }

static void about_tap(lv_event_t *e)
{
    if (!s_about_info || !s_about_qr) return;
    bool qr = lv_obj_has_flag(s_about_qr, LV_OBJ_FLAG_HIDDEN);
    if (qr) {
        lv_obj_add_flag(s_about_info, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_about_qr, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_about_qr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_about_info, LV_OBJ_FLAG_HIDDEN);
    }
    ui_sfx(SND_CLICK);
}

static lv_obj_t *about_column(lv_obj_t *p)
{
    lv_obj_t *c = ui_box(p);
    lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(c, 6, 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_EVENT_BUBBLE);
    return c;
}

static void build_about(lv_obj_t *p)
{
    lv_obj_set_flex_align(p, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(p, about_tap, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(p, about_del, LV_EVENT_DELETE, NULL);

    s_about_info = about_column(p);
    brand_wordmark_create(s_about_info);
    ui_label(s_about_info, &ui_st_mono_sec, BRAND_PRODUCT);
    lv_obj_t *info = ui_label(s_about_info, &ui_st_mono, NULL);
    lv_label_set_text_fmt(info,
                          "FIRMWARE   %s\n"
                          "OS         " BRAND_OS_NAME "\n"
                          "BOARD      ESP32-S3 LCD 2.8\n"
                          "GNSS       NEO-6M UART1\n"
                          "THEME      %s",
                          ui_version(), ui_theme_name(ui_theme_index()));
    lv_obj_set_style_text_line_space(info, 3, 0);
    ui_label(s_about_info, &ui_st_mono_dim, BRAND_COPYRIGHT);
    ui_label(s_about_info, &ui_st_mono_dim, "TAP: FIRMWARE UPDATES QR");

    s_about_qr = about_column(p);
    ui_label(s_about_qr, &ui_st_mono_sec, "FIRMWARE RELEASES");
    lv_obj_t *box = ui_box(s_about_qr);
    lv_obj_set_size(box, 156, 156);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_add_flag(box, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_t *qr = lv_qrcode_create(box, 140, lv_color_black(), lv_color_white());
    lv_qrcode_update(qr, BRAND_RELEASES_URL, (uint32_t)strlen(BRAND_RELEASES_URL));
    lv_obj_add_flag(qr, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_center(qr);
    lv_obj_t *u = ui_label(s_about_qr, &ui_st_dim, "github.com/RadzuPL/\npersonal-drone-detector/releases");
    lv_obj_set_style_text_font(u, UI_FONT_SMALL, 0);
    lv_obj_set_style_text_align(u, LV_TEXT_ALIGN_CENTER, 0);
    ui_label(s_about_qr, &ui_st_mono_dim, "TAP: BACK");
    lv_obj_add_flag(s_about_qr, LV_OBJ_FLAG_HIDDEN);
}

static void build(lv_obj_t *p, uint8_t i)
{
    lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(p, 8, 0);
    lv_obj_set_style_pad_row(p, 6, 0);
    lv_obj_add_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(p, LV_SCROLLBAR_MODE_OFF);
    if (i == 0) build_display(p);
    else if (i == 1) build_radio(p);
    else build_about(p);
}

static void tick(void)
{
    static uint8_t div;
    if (++div < 10) return;
    div = 0;
    if (s_netinfo) radio_sync();   /* RADIO page is on screen */
    netinfo_update();
}

const ui_app_t app_settings = { "SETUP", LV_SYMBOL_SETTINGS, pages, 3, build, NULL, NULL, tick, &img_icon_settings };
