/*
 * DRONE DETECTOR: Remote ID targets on a north-up radar.
 *   RADAR  radar (drones + operators, auto range), table of active targets
 *   LOG    every aircraft seen this session (also expired ones)
 *   RX     receiver statistics and switches
 * Tapping a row opens all decoded fields on the top layer.
 *
 * Widgets are pooled (one per table slot) and only re-texted / moved on
 * update, so a press on a row is never destroyed under the finger.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../ui_internal.h"
#include "../brand/brand.h"
#include "gnss.h"
#include "rid.h"
#include "ui.h"

static const char *const pages[] = { "RADAR", "LOG", "RX" };

static rid_drone_t D[RID_MAX_DRONES];   /* snapshot, newest first */
static int D_n;
static double C_lat, C_lon;             /* radar centre */
static bool C_fix;

static void snapshot(void)
{
    D_n = rid_get(D, RID_MAX_DRONES);
    C_fix = rid_service_center(&C_lat, &C_lon);
}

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

static void fmt_dist(char *b, size_t n, double m)
{
    if (m < 0) snprintf(b, n, "--");
    else if (m < 1000) snprintf(b, n, "%.0fM", m);
    else if (m < 10000) snprintf(b, n, "%.1fK", m / 1000);
    else snprintf(b, n, "%.0fK", m / 1000);
}

static void fmt_ago(char *b, size_t n, uint32_t ms)
{
    uint32_t s = ms / 1000;
    if (s < 60) snprintf(b, n, "%us", (unsigned)s);
    else if (s < 3600) snprintf(b, n, "%um%02us", (unsigned)(s / 60), (unsigned)(s % 60));
    else snprintf(b, n, "%uh%02um", (unsigned)(s / 3600), (unsigned)(s / 60 % 60));
}

static float shown_height(const rid_drone_t *d)
{
    return d->height_m > -1000.0f ? d->height_m : d->alt_geo_m;
}

static const char *short_id(const rid_drone_t *d)
{
    return d->uas_id[0] ? d->uas_id : "(NO ID)";
}

/* Swap the one theme style an object carries (kept in user_data). Unlike
 * lv_obj_remove_style(obj, NULL, ...) this leaves local size/pos alone. */
static void set_style(lv_obj_t *o, lv_style_t *st)
{
    lv_style_t *cur = lv_obj_get_user_data(o);
    if (cur == st) return;
    if (cur) lv_obj_remove_style(o, cur, 0);
    lv_obj_add_style(o, st, 0);
    lv_obj_set_user_data(o, st);
}

/* IDs differ at the end (serial numbers): keep the tail when cutting */
static const char *id_tail(const rid_drone_t *d, int w)
{
    const char *id = short_id(d);
    int n = (int)strlen(id);
    return n > w ? id + n - w : id;
}

static int find_mac(const uint8_t mac[6])
{
    for (int i = 0; i < D_n; i++)
        if (!memcmp(D[i].mac, mac, 6)) return i;
    return -1;
}

/* -------------------------------------------------------- detail view */

static struct { lv_obj_t *root, *txt, *title; uint8_t mac[6]; } X;

static void detail_close(void)
{
    if (X.root) lv_obj_del(X.root);   /* null_on_delete clears X.root */
}

static void detail_close_cb(lv_event_t *e) { detail_close(); }

static void detail_update(void)
{
    int i = find_mac(X.mac);
    if (i < 0) { lv_label_set_text(X.txt, "TARGET LOST"); return; }
    const rid_drone_t *d = &D[i];
    uint32_t now = rid_now_ms();
    char dist[16] = "--", brg[16] = "--", odist[16] = "--", ago[16], first[16], mind[16];
    if (d->has_loc) {
        fmt_dist(dist, sizeof dist, rid_distance_m(C_lat, C_lon, d->lat, d->lon));
        snprintf(brg, sizeof brg, "%03.0f", rid_bearing_deg(C_lat, C_lon, d->lat, d->lon));
    }
    if (d->has_op) fmt_dist(odist, sizeof odist, rid_distance_m(C_lat, C_lon, d->op_lat, d->op_lon));
    fmt_ago(ago, sizeof ago, now - d->last_ms);
    fmt_ago(first, sizeof first, now - d->first_ms);
    fmt_dist(mind, sizeof mind, d->min_dist_m);
    static const char *const idt[] = { "NONE", "SERIAL", "CAA REG", "UTM", "SESSION" };

    lv_label_set_text(X.title, short_id(d));
    ui_label_printf(X.txt,
        "STATUS  %s%s\n"
        "UA      %s\n"
        "ID TYPE %s\n"
        "LINK    %s %ddBm\n"
        "MAC     %02X:%02X:%02X:%02X:%02X:%02X\n"
        "--- POSITION\n"
        "LAT     %.6f\n"
        "LON     %.6f\n"
        "DIST    %s  BRG %s\n"
        "HEIGHT  %.1fM (%s)\n"
        "ALT GEO %.1fM\n"
        "ALT BAR %.1fM\n"
        "SPEED   %.1fM/S  %.0fKM/H\n"
        "V.SPEED %+.1fM/S\n"
        "TRACK   %.0f\n"
        "ACC H/V %u/%u (ASTM)\n"
        "--- OPERATOR\n"
        "OP ID   %s\n"
        "OP LAT  %.6f\n"
        "OP LON  %.6f\n"
        "OP DIST %s\n"
        "EU CAT  %u CLASS %u\n"
        "SELF ID %s\n"
        "--- LOG\n"
        "SEEN    %s AGO, FIRST %s\n"
        "MSGS    %u\n"
        "MAX H   %.0fM  MIN DIST %s",
        rid_status_name(d->status), rid_is_active(d) ? "" : " (LOST)",
        rid_ua_type_name(d->ua_type),
        d->id_type < 5 ? idt[d->id_type] : "?",
        rid_transport_name(d->transport), d->rssi,
        d->mac[0], d->mac[1], d->mac[2], d->mac[3], d->mac[4], d->mac[5],
        d->has_loc ? d->lat : 0.0, d->has_loc ? d->lon : 0.0,
        dist, brg,
        (double)d->height_m, d->height_ref ? "AGL" : "TAKEOFF",
        (double)d->alt_geo_m, (double)d->alt_baro_m,
        (double)(d->speed_ms < 0 ? 0 : d->speed_ms), (double)(d->speed_ms < 0 ? 0 : d->speed_ms * 3.6f),
        (double)d->vspeed_ms,
        (double)d->track_deg,
        d->h_acc, d->v_acc,
        d->operator_id[0] ? d->operator_id : "--",
        d->has_op ? d->op_lat : 0.0, d->has_op ? d->op_lon : 0.0,
        odist,
        d->ua_category, d->ua_class,
        d->self_id[0] ? d->self_id : "--",
        ago, first,
        (unsigned)d->msgs,
        (double)(d->max_height_m > -1000.0f ? d->max_height_m : 0), mind);
}

static void detail_open(const uint8_t mac[6])
{
    detail_close();
    memcpy(X.mac, mac, 6);
    lv_obj_t *o = ui_box(lv_layer_top());
    lv_obj_move_to_index(o, 0);   /* below the quick panel and toasts */
    track(o, &X.root);
    lv_obj_add_style(o, &ui_st_panel, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_size(o, UI_W, UI_CONTENT_H);
    lv_obj_set_pos(o, 0, UI_CONTENT_Y);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    ui_claim_drag(o);   /* no page swipe underneath while reading */

    X.title = ui_label(o, &ui_st_mono_sec, "");
    lv_obj_set_pos(X.title, 8, 8);
    lv_obj_t *b = ui_btn(o, "X", detail_close_cb, NULL);
    lv_obj_set_size(b, 36, 26);
    lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -4, 3);

    lv_obj_t *sc = lv_obj_create(o);
    lv_obj_remove_style_all(sc);
    lv_obj_set_size(sc, UI_W - 8, UI_CONTENT_H - 36);
    lv_obj_set_pos(sc, 4, 32);
    lv_obj_set_scroll_dir(sc, LV_DIR_VER);
    ui_claim_drag(sc);
    X.txt = ui_label(sc, &ui_st_mono, "");
    lv_obj_set_style_text_line_space(X.txt, 3, 0);
    lv_obj_set_pos(X.txt, 4, 0);
    detail_update();
}

/* ------------------------------------------------------ list (pooled) */

typedef struct {
    lv_obj_t *box, *lbl;
    uint8_t mac[6];
} row_t;

static void row_click(lv_event_t *e)
{
    row_t *r = lv_event_get_user_data(e);
    detail_open(r->mac);
}

static lv_obj_t *list_create(lv_obj_t *parent, row_t *rows, int n, lv_coord_t row_h)
{
    lv_obj_t *l = lv_obj_create(parent);
    lv_obj_remove_style_all(l);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    for (int i = 0; i < n; i++) {
        row_t *r = &rows[i];
        r->box = ui_box(l);
        lv_obj_set_size(r->box, LV_PCT(100), row_h);
        lv_obj_add_flag(r->box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_style(r->box, &ui_st_fill_dim, LV_STATE_PRESSED);
        lv_obj_add_event_cb(r->box, row_click, LV_EVENT_CLICKED, r);
        r->lbl = ui_label(r->box, NULL, "");
        set_style(r->lbl, &ui_st_mono);
        lv_obj_align(r->lbl, LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_flag(r->box, LV_OBJ_FLAG_HIDDEN);
    }
    return l;
}

static void row_set(row_t *r, const rid_drone_t *d, lv_style_t *st)
{
    memcpy(r->mac, d->mac, 6);
    set_style(r->lbl, st);
    lv_obj_clear_flag(r->box, LV_OBJ_FLAG_HIDDEN);
}

/* -------------------------------------------------------------- RADAR */

#define RR      80                 /* radar radius, px */
#define RCX     (UI_W / 2)
#define RCY     (14 + RR)
#define MARK    7
#define ROWS    RID_MAX_DRONES

static const uint16_t s_ranges[] = { 150, 300, 600, 1500, 3000, 6000, 15000 };   /* outer ring, m */
#define N_RANGES (int)(sizeof(s_ranges) / sizeof(s_ranges[0]))

static struct {
    lv_obj_t *root, *sat, *acc, *scope, *sweep, *scale, *mode, *nofix, *count, *list, *empty, *demo;
    lv_obj_t *drone[ROWS], *dlbl[ROWS], *op[ROWS], *link[ROWS];
    row_t rows[ROWS];
} R;
static lv_point_t s_link_pts[ROWS][2];
static lv_point_t s_sweep_pts[2];
static lv_point_t s_cross_pts[2][2];
static int s_range_sel = -1;      /* -1 auto, else index into s_ranges */
static uint16_t s_sweep_deg;

static void scope_click(lv_event_t *e)
{
    s_range_sel = s_range_sel + 1 >= N_RANGES ? -1 : s_range_sel + 1;
}

static void radar_demo_cb(lv_event_t *e)
{
    settings_set_demo(!g_state.demo_mode);
    qp_sync();
    shell_toast(g_state.demo_mode ? "DEMO TARGETS ON" : "DEMO TARGETS OFF");
}

static void radar_clear_cb(lv_event_t *e)
{
    rid_clear();
    shell_toast("HISTORY CLEARED");
}

static void radar_build(lv_obj_t *p)
{
    track(p, &R.root);
    memset(R.rows, 0, sizeof(R.rows));

    /* corners: satellites | accuracy */
    lv_obj_t *t = ui_label(p, &ui_st_mono_dim, "SAT");
    lv_obj_set_pos(t, 4, 2);
    R.sat = ui_label(p, &ui_st_title, "--");
    lv_obj_set_pos(R.sat, 4, 12);
    t = ui_label(p, &ui_st_mono_dim, "ACC");
    lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -4, 2);
    R.acc = ui_label(p, &ui_st_title, "--");
    lv_obj_align(R.acc, LV_ALIGN_TOP_RIGHT, -4, 12);

    /* scope */
    R.scope = ui_box(p);
    lv_obj_set_size(R.scope, RR * 2 + 1, RR * 2 + 1);
    lv_obj_set_pos(R.scope, RCX - RR, RCY - RR);
    lv_obj_add_flag(R.scope, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(R.scope, scope_click, LV_EVENT_CLICKED, NULL);
    for (int i = 3; i >= 1; i--) {
        lv_coord_t r = RR * i / 3;
        lv_obj_t *c = ui_box(R.scope);
        lv_obj_add_style(c, i == 3 ? &ui_st_frame : &ui_st_frame_dim, 0);
        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_size(c, r * 2 + 1, r * 2 + 1);
        lv_obj_center(c);
    }
    s_cross_pts[0][0] = (lv_point_t){ RR, 0 };
    s_cross_pts[0][1] = (lv_point_t){ RR, RR * 2 };
    s_cross_pts[1][0] = (lv_point_t){ 0, RR };
    s_cross_pts[1][1] = (lv_point_t){ RR * 2, RR };
    for (int i = 0; i < 2; i++) {
        lv_obj_t *l = lv_line_create(R.scope);
        lv_line_set_points(l, s_cross_pts[i], 2);
        lv_obj_add_style(l, &ui_st_line_dim, 0);
        lv_obj_set_style_line_width(l, 1, 0);
        lv_obj_set_style_line_opa(l, LV_OPA_50, 0);
    }
    R.sweep = lv_line_create(R.scope);
    s_sweep_pts[0] = s_sweep_pts[1] = (lv_point_t){ RR, RR };
    lv_line_set_points(R.sweep, s_sweep_pts, 2);
    lv_obj_add_style(R.sweep, &ui_st_line_pri, 0);
    lv_obj_set_style_line_width(R.sweep, 2, 0);
    lv_obj_set_style_line_opa(R.sweep, LV_OPA_40, 0);

    lv_obj_t *n = ui_label(p, &ui_st_mono_sec, "N");
    lv_obj_align_to(n, R.scope, LV_ALIGN_OUT_TOP_MID, 0, 0);
    lv_obj_t *me = ui_box(R.scope);
    lv_obj_add_style(me, &ui_st_fill_pri, 0);
    lv_obj_set_size(me, 3, 3);
    lv_obj_center(me);

    for (int i = 0; i < ROWS; i++) {
        R.link[i] = lv_line_create(R.scope);
        lv_obj_add_style(R.link[i], &ui_st_line_dim, 0);
        lv_obj_set_style_line_width(R.link[i], 1, 0);
        R.op[i] = ui_box(R.scope);
        lv_obj_add_style(R.op[i], &ui_st_frame, 0);
        lv_obj_set_style_radius(R.op[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_size(R.op[i], MARK, MARK);
        R.drone[i] = ui_box(R.scope);
        set_style(R.drone[i], &ui_st_fill_sec);
        lv_obj_set_size(R.drone[i], MARK, MARK);
        R.dlbl[i] = ui_label(R.scope, &ui_st_mono_sec, "");
        lv_obj_add_flag(R.link[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.op[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.drone[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.dlbl[i], LV_OBJ_FLAG_HIDDEN);
    }

    /* scale, described outside the circle */
    R.scale = ui_label(p, &ui_st_mono, "");
    lv_obj_set_style_text_align(R.scale, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(R.scale, LV_ALIGN_TOP_RIGHT, -4, RCY + RR - 22);
    R.mode = ui_label(p, &ui_st_mono_dim, "");
    lv_obj_set_pos(R.mode, 4, RCY + RR - 22);
    R.nofix = ui_label(p, &ui_st_mono_alert, "NO FIX\nDEMO CTR");
    lv_obj_set_pos(R.nofix, 4, RCY - 8);
    R.count = ui_label(p, &ui_st_mono_sec, "");
    lv_obj_align(R.count, LV_ALIGN_TOP_RIGHT, -4, RCY - 8);

    /* left of the scope: demo targets on/off, clear table + log */
    R.demo = ui_btn(p, "DEMO", radar_demo_cb, NULL);
    lv_obj_set_size(R.demo, 38, 22);
    lv_obj_set_pos(R.demo, 1, RCY - 26);
    lv_obj_t *clr = ui_btn(p, "CLR", radar_clear_cb, NULL);
    lv_obj_set_size(clr, 38, 22);
    lv_obj_set_pos(clr, 1, RCY + 2);

    /* table */
    lv_obj_t *hdr = ui_label(p, &ui_st_mono_dim, "# ID          DIST  ALT SPD");
    lv_obj_set_pos(hdr, 6, RCY + RR + 6);
    lv_obj_t *rule = ui_box(p);
    lv_obj_add_style(rule, &ui_st_fill_dim, 0);
    lv_obj_set_size(rule, UI_W - 8, 1);
    lv_obj_set_pos(rule, 4, RCY + RR + 16);
    R.list = list_create(p, R.rows, ROWS, 13);
    lv_obj_set_pos(R.list, 4, RCY + RR + 18);
    lv_obj_set_size(R.list, UI_W - 8, UI_CONTENT_H - 12 - (RCY + RR + 18));
    R.empty = ui_label(R.list, &ui_st_mono_dim, "  NO REMOTE ID TARGETS");
}

static void radar_sweep(void)
{
    s_sweep_deg = (uint16_t)((s_sweep_deg + 12) % 360);
    float a = s_sweep_deg * (float)M_PI / 180.0f;
    s_sweep_pts[1].x = (lv_coord_t)(RR + (RR - 1) * sinf(a));
    s_sweep_pts[1].y = (lv_coord_t)(RR - (RR - 1) * cosf(a));
    lv_line_set_points(R.sweep, s_sweep_pts, 2);
}

/* project lat/lon to scope px; returns false if clamped to the rim */
static bool project(double lat, double lon, float range_m, lv_coord_t *x, lv_coord_t *y)
{
    double dist = rid_distance_m(C_lat, C_lon, lat, lon);
    double brg = rid_bearing_deg(C_lat, C_lon, lat, lon) * M_PI / 180.0;
    double r = dist / range_m * RR;
    bool in = r <= RR;
    if (!in) r = RR;
    *x = (lv_coord_t)lround(RR + r * sin(brg));
    *y = (lv_coord_t)lround(RR - r * cos(brg));
    return in;
}

static void radar_update(void)
{
    /* corners */
    if (g_state.gps_sats_view) ui_label_printf(R.sat, "%02u", (unsigned)g_state.gps_sats_used);
    else lv_label_set_text(R.sat, "--");
    if (g_state.gps_hacc_m >= 0) ui_label_printf(R.acc, "%.0fM", (double)g_state.gps_hacc_m);
    else lv_label_set_text(R.acc, "--");
    if (C_fix) lv_obj_add_flag(R.nofix, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(R.nofix, LV_OBJ_FLAG_HIDDEN);

    /* range */
    double far = 0;
    int act = 0;
    for (int i = 0; i < D_n; i++) {
        if (!rid_is_active(&D[i])) continue;
        act++;
        if (D[i].has_loc) far = fmax(far, rid_distance_m(C_lat, C_lon, D[i].lat, D[i].lon));
        if (D[i].has_op) far = fmax(far, rid_distance_m(C_lat, C_lon, D[i].op_lat, D[i].op_lon));
    }
    int ri = s_range_sel;
    if (ri < 0) {
        ri = N_RANGES - 1;
        for (int i = 0; i < N_RANGES; i++)
            if (s_ranges[i] >= far * 1.08) { ri = i; break; }
    }
    float range = s_ranges[ri];
    char ring[16], outer[16];
    fmt_dist(ring, sizeof ring, range / 3);
    fmt_dist(outer, sizeof outer, range);
    ui_label_printf(R.scale, "%s/RING\nR %s", ring, outer);
    lv_label_set_text(R.mode, s_range_sel < 0 ? "AUTO\nNORTH^" : "MAN\nNORTH^");
    ui_label_printf(R.count, "TGT\n%02d", act);
    if (g_state.demo_mode) lv_obj_add_state(R.demo, LV_STATE_CHECKED);
    else lv_obj_clear_state(R.demo, LV_STATE_CHECKED);

    /* markers + table */
    int k = 0;
    for (int i = 0; i < D_n && k < ROWS; i++) {
        const rid_drone_t *d = &D[i];
        if (!rid_is_active(d)) continue;
        lv_coord_t dx = 0, dy = 0, ox, oy;
        bool emerg = d->status >= 3;
        if (d->has_loc) {
            bool in = project(d->lat, d->lon, range, &dx, &dy);
            lv_obj_set_pos(R.drone[k], dx - MARK / 2, dy - MARK / 2);
            set_style(R.drone[k], in ? &ui_st_fill_sec : &ui_st_frame_sec);   /* hollow: off scale */
            lv_obj_set_style_radius(R.drone[k], emerg ? LV_RADIUS_CIRCLE : 0, 0);   /* emergency: round */
            lv_obj_clear_flag(R.drone[k], LV_OBJ_FLAG_HIDDEN);
            ui_label_printf(R.dlbl[k], "%d", k + 1);
            lv_obj_set_pos(R.dlbl[k], dx + 5, dy - 10);
            lv_obj_clear_flag(R.dlbl[k], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(R.drone[k], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(R.dlbl[k], LV_OBJ_FLAG_HIDDEN);
        }
        if (d->has_op) {
            project(d->op_lat, d->op_lon, range, &ox, &oy);
            lv_obj_set_pos(R.op[k], ox - MARK / 2, oy - MARK / 2);
            lv_obj_clear_flag(R.op[k], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(R.op[k], LV_OBJ_FLAG_HIDDEN);
        }
        if (d->has_loc && d->has_op) {
            s_link_pts[k][0] = (lv_point_t){ dx, dy };
            s_link_pts[k][1] = (lv_point_t){ ox, oy };
            lv_line_set_points(R.link[k], s_link_pts[k], 2);
            lv_obj_clear_flag(R.link[k], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(R.link[k], LV_OBJ_FLAG_HIDDEN);
        }

        char dist[12] = "--", alt[8] = "--", spd[8] = "--";
        if (d->has_loc) fmt_dist(dist, sizeof dist, rid_distance_m(C_lat, C_lon, d->lat, d->lon));
        float h = shown_height(d);
        if (h > -1000.0f) snprintf(alt, sizeof alt, "%.0f", (double)h);
        if (d->speed_ms >= 0) snprintf(spd, sizeof spd, "%.0f", (double)d->speed_ms);
        row_t *r = &R.rows[k];
        row_set(r, d, emerg ? &ui_st_mono_alert : &ui_st_mono);
        ui_label_printf(r->lbl, "%-2d%-11s %5s %4s %3s", k + 1, id_tail(d, 11), dist, alt, spd);
        k++;
    }
    for (int i = k; i < ROWS; i++) {
        lv_obj_add_flag(R.drone[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.dlbl[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.op[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.link[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(R.rows[i].box, LV_OBJ_FLAG_HIDDEN);
    }
    if (k) lv_obj_add_flag(R.empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(R.empty, LV_OBJ_FLAG_HIDDEN);
}

/* ---------------------------------------------------------------- LOG */

static struct { lv_obj_t *root, *sum, *empty; row_t rows[ROWS]; } L;

static void log_clear_cb(lv_event_t *e) { rid_clear(); }

static void log_build(lv_obj_t *p)
{
    track(p, &L.root);
    memset(L.rows, 0, sizeof(L.rows));
    lv_obj_t *h = ui_header(p, "SESSION LOG");
    lv_obj_set_pos(h, 6, 4);
    lv_obj_set_width(h, UI_W - 12);
    L.sum = ui_label(p, &ui_st_mono_sec, "");
    lv_obj_set_pos(L.sum, 6, 22);
    lv_obj_t *b = ui_btn(p, "CLEAR", log_clear_cb, NULL);
    lv_obj_set_size(b, 64, 22);
    lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -6, 18);
    lv_obj_t *l = list_create(p, L.rows, ROWS, 26);
    lv_obj_set_pos(l, 4, 46);
    lv_obj_set_size(l, UI_W - 8, UI_CONTENT_H - 12 - 48);
    L.empty = ui_label(l, &ui_st_mono_dim, "  NOTHING HEARD YET");
}

static void log_update(void)
{
    uint32_t now = rid_now_ms();
    int act = 0;
    for (int i = 0; i < D_n; i++) {
        const rid_drone_t *d = &D[i];
        bool on = rid_is_active(d);
        act += on;
        char ago[16], first[16], mind[16], maxh[12] = "--";
        fmt_ago(ago, sizeof ago, now - d->last_ms);
        fmt_ago(first, sizeof first, now - d->first_ms);
        fmt_dist(mind, sizeof mind, d->min_dist_m);
        if (d->max_height_m > -1000.0f) snprintf(maxh, sizeof maxh, "%.0fM", (double)d->max_height_m);
        row_set(&L.rows[i], d, on ? (d->status >= 3 ? &ui_st_mono_alert : &ui_st_mono) : &ui_st_mono_dim);
        ui_label_printf(L.rows[i].lbl, "%c %-19s %s\n  %s/%s AGO ^%s MIN %s",
                        on ? '>' : ' ', id_tail(d, 19), rid_transport_name(d->transport),
                        first, ago, maxh, mind);
    }
    for (int i = D_n; i < ROWS; i++) lv_obj_add_flag(L.rows[i].box, LV_OBJ_FLAG_HIDDEN);
    if (D_n) lv_obj_add_flag(L.empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(L.empty, LV_OBJ_FLAG_HIDDEN);
    ui_label_printf(L.sum, "%d SEEN / %d ACTIVE", D_n, act);
}

/* ----------------------------------------------------------------- RX */

static struct { lv_obj_t *root, *txt, *rx, *demo; } Q;
static rid_stats_t s_prev;
static uint32_t s_prev_ms;
static float s_rate;

static void rx_toggle(lv_event_t *e)
{
    bool on = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    if (lv_event_get_user_data(e)) settings_set_demo(on);
    else settings_set_rid(on);
    qp_sync();
}

static void rx_build(lv_obj_t *p)
{
    track(p, &Q.root);
    lv_obj_t *h = ui_header(p, "RECEIVER");
    lv_obj_set_pos(h, 6, 4);
    lv_obj_set_width(h, UI_W - 12);

    Q.rx = ui_btn(p, "R-ID RX", rx_toggle, NULL);
    lv_obj_add_flag(Q.rx, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_size(Q.rx, 108, 30);
    lv_obj_set_pos(Q.rx, 6, 22);
    Q.demo = ui_btn(p, "DEMO", rx_toggle, (void *)1);
    lv_obj_add_flag(Q.demo, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_size(Q.demo, 108, 30);
    lv_obj_set_pos(Q.demo, UI_W - 114, 22);

    Q.txt = ui_label(p, &ui_st_mono, "");
    lv_obj_set_pos(Q.txt, 8, 62);
    lv_obj_set_style_text_line_space(Q.txt, 4, 0);

    lv_obj_t *note = ui_label(p, &ui_st_dim,
        "Range (line of sight): BT4 ~100-300 m, BT5 LR and Wi-Fi up to ~1 km. "
        "Only drones that broadcast Remote ID are shown.");
    lv_obj_set_style_text_font(note, UI_FONT_SMALL, 0);
    lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(note, UI_W - 16);
    lv_obj_align(note, LV_ALIGN_BOTTOM_LEFT, 8, -4);
    s_prev_ms = 0;
}

static void rx_update(void)
{
    rid_stats_t s;
    rid_get_stats(&s);
    uint32_t now = rid_now_ms();
    uint32_t tot = 0, ptot = 0;
    for (int i = 0; i < RID_TR_COUNT; i++) { tot += s.frames[i]; ptot += s_prev.frames[i]; }
    if (s_prev_ms && now - s_prev_ms >= 900) {
        s_rate = (tot >= ptot ? tot - ptot : 0) * 1000.0f / (float)(now - s_prev_ms);
        s_prev = s;
        s_prev_ms = now;
    } else if (!s_prev_ms) {
        s_prev = s;
        s_prev_ms = now;
    }
    if (g_state.rid_scan) lv_obj_add_state(Q.rx, LV_STATE_CHECKED);
    else lv_obj_clear_state(Q.rx, LV_STATE_CHECKED);
    if (g_state.demo_mode) lv_obj_add_state(Q.demo, LV_STATE_CHECKED);
    else lv_obj_clear_state(Q.demo, LV_STATE_CHECKED);

    char ch[8] = "--";
    if (g_state.rid_scan && s.channel) snprintf(ch, sizeof ch, "%u", s.channel);
    ui_label_printf(Q.txt,
        "STATE    %s%s\n"
        "WIFI CH  %s (1/6/11 HOP)\n"
        "RATE     %.1f FRAMES/S\n"
        "BT4      %u\n"
        "BT5 LR   %u\n"
        "WIFI BCN %u\n"
        "WIFI NAN %u\n"
        "DEMO     %u\n"
        "BAD      %u\n"
        "MGMT/ADV %u / %u\n"
        "ACTIVE   %u TARGETS",
        g_state.rid_scan ? "LISTENING" : "OFF", g_state.demo_mode ? " +DEMO" : "",
        ch, (double)s_rate,
        (unsigned)s.frames[RID_TR_BLE4], (unsigned)s.frames[RID_TR_BLE5],
        (unsigned)s.frames[RID_TR_WIFI_BEACON], (unsigned)s.frames[RID_TR_WIFI_NAN],
        (unsigned)s.frames[RID_TR_DEMO], (unsigned)s.bad,
        (unsigned)s.wifi_mgmt, (unsigned)s.ble_adv, (unsigned)g_state.drones_seen);
}

/* --------------------------------------------------------------- app */

static void build(lv_obj_t *p, uint8_t i)
{
    snapshot();
    switch (i) {
    case 0: radar_build(p); radar_update(); break;
    case 1: log_build(p); log_update(); break;
    default: rx_build(p); rx_update(); break;
    }
}

static void tick(void)
{
    static uint8_t div;
    if (R.root) radar_sweep();
    if (++div < 5) return;   /* tables at 2 Hz */
    div = 0;
    snapshot();
    if (R.root) radar_update();
    if (L.root) log_update();
    if (Q.root) rx_update();
    if (X.root) detail_update();
}

static void leave(void) { detail_close(); }

const ui_app_t app_drone = { "DRONES", LV_SYMBOL_EYE_OPEN, pages, 3, build, NULL, leave, tick, &img_icon_drone };

/* simulator / tests: open the detail view of the n-th active target */
void ui_debug_drone_detail(int n)
{
    snapshot();
    for (int i = 0; i < D_n; i++)
        if (rid_is_active(&D[i]) && n-- == 0) { detail_open(D[i].mac); return; }
}
