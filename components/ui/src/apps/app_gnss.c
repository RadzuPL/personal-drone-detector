/*
 * GNSS app (NEO-6M): SKY plot, SIGNAL bars, SPEED (bike computer), POS.
 * Each page keeps its widget pointers in a struct that is cleared when the
 * page object is deleted, so the tick only touches the page on screen.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../ui_internal.h"
#include "../brand/brand.h"
#include "gnss.h"

static const char *const pages[] = { "SKY", "SIGNAL", "SPEED", "POS" };

static gnss_data_t G;           /* snapshot shared by the page updaters */

/* ------------------------------------------------------------ helpers */

static void null_on_delete(lv_event_t *e)
{
    lv_obj_t **root = lv_event_get_user_data(e);
    *root = NULL;
}

static void track(lv_obj_t *page, lv_obj_t **root)
{
    *root = page;
    lv_obj_add_event_cb(page, null_on_delete, LV_EVENT_DELETE, root);
}

static const char *fix_name(void)
{
    if (!G.link) return "LINK?";
    return G.fix >= 3 ? "3D" : G.fix == 2 ? "2D" : "NOFIX";
}

static lv_obj_t *nolink_banner(lv_obj_t *parent)
{
    lv_obj_t *b = ui_box(parent);
    lv_obj_add_style(b, &ui_st_panel, 0);
    lv_obj_add_style(b, &ui_st_frame_sec, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_size(b, 200, 52);
    lv_obj_center(b);
    lv_obj_t *t = ui_label(b, &ui_st_mono_alert, "NO GNSS LINK");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_t *h = ui_label(b, &ui_st_mono_dim, "CHECK J6 / NEO-6M\n9600 BAUD NMEA");
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(h, LV_ALIGN_BOTTOM_MID, 0, -4);
    return b;
}

/* ---------------------------------------------------------------- SKY */

#define SKY_R   92
static struct { lv_obj_t *root, *info, *plot, *dots, *nolink; } S;
static lv_point_t s_cross[2][2];

static void sky_build(lv_obj_t *p)
{
    track(p, &S.root);
    S.info = ui_label(p, &ui_st_mono, "");
    lv_obj_set_pos(S.info, 8, 6);

    S.plot = ui_box(p);
    lv_obj_set_size(S.plot, SKY_R * 2 + 1, SKY_R * 2 + 1);
    lv_obj_align(S.plot, LV_ALIGN_TOP_MID, 0, 26);
    static const int rings[] = { 90, 60, 30 };
    for (int i = 0; i < 3; i++) {
        lv_coord_t r = SKY_R * rings[i] / 90;
        lv_obj_t *c = ui_box(S.plot);
        lv_obj_add_style(c, i == 0 ? &ui_st_frame : &ui_st_frame_dim, 0);
        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_size(c, r * 2, r * 2);
        lv_obj_center(c);
    }
    s_cross[0][0] = (lv_point_t){ SKY_R, 0 };
    s_cross[0][1] = (lv_point_t){ SKY_R, SKY_R * 2 };
    s_cross[1][0] = (lv_point_t){ 0, SKY_R };
    s_cross[1][1] = (lv_point_t){ SKY_R * 2, SKY_R };
    for (int i = 0; i < 2; i++) {
        lv_obj_t *l = lv_line_create(S.plot);
        lv_line_set_points(l, s_cross[i], 2);
        lv_obj_add_style(l, &ui_st_line_dim, 0);
        lv_obj_set_style_line_width(l, 1, 0);
    }
    static const char *const nesw[] = { "N", "E", "S", "W" };
    static const lv_align_t al[] = { LV_ALIGN_TOP_MID, LV_ALIGN_RIGHT_MID, LV_ALIGN_BOTTOM_MID, LV_ALIGN_LEFT_MID };
    for (int i = 0; i < 4; i++) {
        lv_obj_t *l = ui_label(p, i ? &ui_st_mono_dim : &ui_st_mono_sec, nesw[i]);
        lv_obj_align_to(l, S.plot, al[i], i == 1 ? 10 : i == 3 ? -10 : 0, i == 0 ? -10 : i == 2 ? 10 : 0);
    }
    S.dots = ui_box(S.plot);
    lv_obj_set_size(S.dots, SKY_R * 2 + 1, SKY_R * 2 + 1);

    lv_obj_t *lg = ui_box(p);
    lv_obj_set_size(lg, 224, 12);
    lv_obj_align(lg, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_set_flex_flow(lg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(lg, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_label(lg, &ui_st_mono_sec, "#USED");
    ui_label(lg, &ui_st_mono, "#TRACK");
    ui_label(lg, &ui_st_mono_dim, "oSEARCH");

    S.nolink = nolink_banner(p);
}

static void sky_update(void)
{
    ui_label_printf(S.info, "FIX %-5s SAT %02u/%02u HDOP %.1f", fix_name(),
                          (unsigned)G.sats_used, (unsigned)G.sats_view, (double)G.hdop);
    lv_obj_clean(S.dots);
    for (int i = 0; i < G.sat_count; i++) {
        const gnss_sat_t *s = &G.sats[i];
        if (s->elev < 0 || s->az < 0) continue;
        float r = SKY_R * (90 - s->elev) / 90.0f;
        float a = s->az * (float)M_PI / 180.0f;
        lv_coord_t x = (lv_coord_t)(SKY_R + r * sinf(a));
        lv_coord_t y = (lv_coord_t)(SKY_R - r * cosf(a));
        lv_obj_t *d = ui_box(S.dots);
        lv_obj_set_size(d, 9, 9);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_add_style(d, s->used ? &ui_st_fill_sec : s->snr > 0 ? &ui_st_fill_pri : &ui_st_frame_dim, 0);
        lv_obj_set_pos(d, x - 4, y - 4);
        lv_obj_t *l = ui_label(S.dots, s->used ? &ui_st_mono_sec : &ui_st_mono_dim, NULL);
        ui_label_printf(l, "%u", s->prn);
        lv_obj_set_pos(l, x + 6, y - 4);
    }
    if (G.link) lv_obj_add_flag(S.nolink, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(S.nolink, LV_OBJ_FLAG_HIDDEN);
}

/* ------------------------------------------------------------- SIGNAL */

#define BAR_H   150
#define BAR_MAX 12
static struct { lv_obj_t *root, *bars, *dop, *stat, *raw, *nolink; } Q;

static void sig_build(lv_obj_t *p)
{
    track(p, &Q.root);
    lv_obj_t *h = ui_header(p, "SIGNAL  SNR dB-Hz");
    lv_obj_set_width(h, 224);
    lv_obj_set_pos(h, 8, 4);

    lv_obj_t *frame = ui_box(p);
    lv_obj_add_style(frame, &ui_st_frame_dim, 0);
    lv_obj_set_style_border_side(frame, LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_size(frame, 224, BAR_H + 2);
    lv_obj_set_pos(frame, 8, 24);
    /* 10 dB grid labels */
    for (int db = 10; db <= 50; db += 20) {
        lv_obj_t *g = ui_box(frame);
        lv_obj_add_style(g, &ui_st_fill_dim, 0);
        lv_obj_set_style_bg_opa(g, LV_OPA_30, 0);
        lv_obj_set_size(g, 222, 1);
        lv_obj_set_pos(g, 1, BAR_H - BAR_H * db / 50);
        lv_obj_t *l = ui_label(frame, &ui_st_mono_dim, NULL);
        ui_label_printf(l, "%d", db);
        lv_obj_set_pos(l, 204, BAR_H - BAR_H * db / 50 + 2);
    }
    Q.bars = ui_box(p);
    lv_obj_set_size(Q.bars, 224, BAR_H + 14);
    lv_obj_set_pos(Q.bars, 8, 24);

    Q.dop = ui_label(p, &ui_st_mono, "");
    lv_obj_set_pos(Q.dop, 8, 24 + BAR_H + 18);
    Q.stat = ui_label(p, &ui_st_mono_dim, "");
    lv_obj_set_pos(Q.stat, 8, 24 + BAR_H + 32);
    /* raw last RMC: shows whether the receiver sends a time at all */
    Q.raw = ui_label(p, &ui_st_mono_dim, "");
    lv_label_set_long_mode(Q.raw, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(Q.raw, 224);
    lv_obj_set_pos(Q.raw, 8, 24 + BAR_H + 56);
    Q.nolink = nolink_banner(p);
}

static int by_snr(const void *a, const void *b)
{
    return ((const gnss_sat_t *)b)->snr - ((const gnss_sat_t *)a)->snr;
}

static void sig_update(void)
{
    gnss_sat_t s[GNSS_MAX_SATS];
    int n = G.sat_count;
    memcpy(s, G.sats, sizeof(gnss_sat_t) * n);
    qsort(s, n, sizeof s[0], by_snr);
    if (n > BAR_MAX) n = BAR_MAX;

    lv_obj_clean(Q.bars);
    const int slot = 224 / BAR_MAX;   /* 18 px */
    for (int i = 0; i < n; i++) {
        int snr = s[i].snr < 0 ? 0 : s[i].snr > 50 ? 50 : s[i].snr;
        int h = BAR_H * snr / 50;
        lv_coord_t x = 4 + i * slot;
        if (h > 0) {
            lv_obj_t *b = ui_box(Q.bars);
            lv_obj_add_style(b, s[i].used ? &ui_st_fill_sec : &ui_st_fill_pri, 0);
            lv_obj_set_size(b, slot - 5, h);
            lv_obj_set_pos(b, x, BAR_H - h);
        }
        lv_obj_t *l = ui_label(Q.bars, s[i].used ? &ui_st_mono_sec : &ui_st_mono_dim, NULL);
        ui_label_printf(l, "%02u", s[i].prn % 100);
        lv_obj_set_pos(l, x - 1, BAR_H + 4);
    }
    ui_label_printf(Q.dop, "P %.1f H %.1f V %.1f %s", (double)G.pdop, (double)G.hdop,
                          (double)G.vdop, fix_name());
    int trk = 0, best = 0;
    for (int i = 0; i < G.sat_count; i++)
        if (G.sats[i].snr > 0) { trk++; if (G.sats[i].snr > best) best = G.sats[i].snr; }
    char tm[24] = "WAIT SAT DATA";
    if (G.time_valid && G.time_age_ms < 3000)
        snprintf(tm, sizeof tm, "%02u:%02u:%02u%s", G.hh, G.mm, G.ss, G.date_valid ? "" : " NO DATE");
    ui_label_printf(Q.stat, "NMEA %lu  ERR %lu  TRK %d/%u\nMAX %d DB  TIME %s", (unsigned long)G.sentences,
                    (unsigned long)G.errors, trk, (unsigned)G.sats_view, best, tm);
    lv_label_set_text(Q.raw, G.last_rmc[0] ? G.last_rmc : "NO RMC YET");
    if (G.link) lv_obj_add_flag(Q.nolink, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(Q.nolink, LV_OBJ_FLAG_HIDDEN);
}

/* -------------------------------------------------------------- SPEED */

static struct { lv_obj_t *root, *speed, *hdg, *v[4]; } V;

static void reset_cb(lv_event_t *e)
{
    gnss_trip_reset();
    shell_toast("TRIP RESET");
}

static const char *compass(float deg)
{
    static const char *const n[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    if (deg < 0) return "--";
    return n[(int)((deg + 22.5f) / 45.0f) % 8];
}

static void spd_build(lv_obj_t *p)
{
    track(p, &V.root);
    lv_obj_t *frame = ui_box(p);
    lv_obj_add_style(frame, &ui_st_frame, 0);
    lv_obj_set_size(frame, 224, 104);
    lv_obj_set_pos(frame, 8, 6);
    V.speed = ui_label(frame, &ui_st_big, "0.0");
    lv_obj_align(V.speed, LV_ALIGN_CENTER, -16, -6);
    lv_obj_t *u = ui_label(frame, &ui_st_mono_sec, "KM/H");
    lv_obj_align(u, LV_ALIGN_BOTTOM_RIGHT, -6, -6);
    V.hdg = ui_label(frame, &ui_st_mono, "");
    lv_obj_align(V.hdg, LV_ALIGN_BOTTOM_LEFT, 6, -6);

    static const char *const cap[] = { "MAX KM/H", "AVG KM/H", "DIST KM", "MOVING" };
    for (int i = 0; i < 4; i++) {
        lv_obj_t *c = ui_box(p);
        lv_obj_add_style(c, &ui_st_panel, 0);
        lv_obj_set_style_pad_all(c, 4, 0);
        lv_obj_set_size(c, 110, 54);
        lv_obj_set_pos(c, 8 + (i % 2) * 114, 118 + (i / 2) * 58);
        ui_label(c, &ui_st_mono_dim, cap[i]);
        V.v[i] = ui_label(c, &ui_st_text, "-");
        lv_obj_set_style_text_font(V.v[i], UI_FONT_BIG, 0);
        lv_obj_align(V.v[i], LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    }
    lv_obj_t *b = ui_btn(p, "RESET TRIP", reset_cb, NULL);
    lv_obj_set_size(b, 224, 26);
    lv_obj_set_pos(b, 8, 236);
}

static void spd_update(void)
{
    float v = G.link && G.valid ? G.speed_kmh : 0;
    ui_label_printf(V.speed, v < 100 ? "%.1f" : "%.0f", (double)v);
    ui_label_printf(V.hdg, "HDG %03d %s", G.course_deg < 0 ? 0 : (int)G.course_deg, compass(G.course_deg));
    ui_label_printf(V.v[0], "%.1f", (double)G.max_kmh);
    ui_label_printf(V.v[1], "%.1f", (double)G.avg_kmh);
    ui_label_printf(V.v[2], "%.2f", (double)G.trip_km);
    ui_label_printf(V.v[3], "%lu:%02lu:%02lu", (unsigned long)(G.moving_s / 3600),
                          (unsigned long)(G.moving_s / 60 % 60), (unsigned long)(G.moving_s % 60));
}

/* ---------------------------------------------------------------- POS */

static struct { lv_obj_t *root, *txt; } P;

static void pos_build(lv_obj_t *p)
{
    track(p, &P.root);
    lv_obj_t *h = ui_header(p, "POSITION");
    lv_obj_set_width(h, 224);
    lv_obj_set_pos(h, 8, 4);
    P.txt = ui_label(p, &ui_st_mono, "");
    lv_obj_set_pos(P.txt, 8, 26);
    lv_obj_set_style_text_line_space(P.txt, 6, 0);
}

static void dms(char *b, size_t n, double v, char pos, char neg)
{
    double a = fabs(v);
    int d = (int)a;
    int m = (int)((a - d) * 60);
    double s = ((a - d) * 60 - m) * 60;
    snprintf(b, n, "%3d %02d'%05.2f\" %c", d, m, s, v >= 0 ? pos : neg);
}

static void pos_update(void)
{
    bool ok = G.link && G.valid;
    char la[32], lo[32], loc[8] = "------", acc[24];
    if (ok) {
        dms(la, sizeof la, G.lat, 'N', 'S');
        dms(lo, sizeof lo, G.lon, 'E', 'W');
        gnss_maidenhead(G.lat, G.lon, loc);
    } else {
        strcpy(la, "---");
        strcpy(lo, "---");
    }
    char utc[32] = "-- NO TIME FROM RX";
    char alt[20] = "---";
    if (ok && G.fix >= 3) snprintf(alt, sizeof alt, "%.1f M MSL", (double)G.alt_m);
    bool tfresh = G.time_valid && G.time_age_ms < 3000;
    if (tfresh && G.date_valid)
        snprintf(utc, sizeof utc, "%02u:%02u:%02u %02u.%02u.%04u", G.hh, G.mm, G.ss, G.day, G.mon, G.year);
    else if (tfresh)
        snprintf(utc, sizeof utc, "%02u:%02u:%02u NO DATE", G.hh, G.mm, G.ss);
    if (G.hacc_m >= 0) snprintf(acc, sizeof acc, "%.1f / %.1f M", (double)G.hacc_m, (double)G.vacc_m);
    else snprintf(acc, sizeof acc, "~%.0f M (HDOP)", (double)(G.hdop > 0 ? G.hdop * 2.5f : 0));
    ui_label_printf(P.txt,
        "LAT  %11.6f\n     %s\n"
        "LON  %11.6f\n     %s\n"
        "ALT  %s\n"
        "ACC  %s\n"
        "GRID %s\n"
        "UTC  %s\n"
        "FIX  %s  Q%u  SAT %u/%u",
        ok ? G.lat : 0.0, la, ok ? G.lon : 0.0, lo, alt, acc, loc,
        utc, fix_name(), G.quality, G.sats_used, G.sats_view);
}

/* --------------------------------------------------------------- app */

static void build(lv_obj_t *p, uint8_t i)
{
    gnss_get(&G);
    switch (i) {
    case 0: sky_build(p); sky_update(); break;
    case 1: sig_build(p); sig_update(); break;
    case 2: spd_build(p); spd_update(); break;
    default: pos_build(p); pos_update(); break;
    }
}

static void tick(void)
{
    static uint8_t div;
    if (++div < 5) return;      /* 2 Hz is plenty for 1 Hz NMEA */
    div = 0;
    gnss_get(&G);
    if (S.root) sky_update();
    if (Q.root) sig_update();
    if (V.root) spd_update();
    if (P.root) pos_update();
}

const ui_app_t app_gnss = { "GNSS", LV_SYMBOL_GPS, pages, 4, build, NULL, NULL, tick, &img_icon_gnss };
