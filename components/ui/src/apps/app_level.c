/*
 * LEVEL (QMI8658 accelerometer):
 *   BUBBLE  two-axis bullseye bubble, flat on the back
 *   AXES    two classic single-axis tube levels (X and Y)
 *   CLINO   inclinometer standing on an edge: plumb needle, angle, slope %, hold
 * ZERO stores the current position as level (persisted), CLR drops it,
 * ROT turns the sensor mounting by 90 deg clockwise (persisted).
 */
#include <math.h>
#include <stdio.h>
#include "../ui_internal.h"
#include "../brand/brand.h"
#include "imu.h"

static const char *const pages[] = { "BUBBLE", "AXES", "CLINO" };
static imu_data_t I;

#define LEVEL_OK_DEG 0.3f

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

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static lv_obj_t *nosensor_banner(lv_obj_t *parent)
{
    lv_obj_t *b = ui_box(parent);
    lv_obj_add_style(b, &ui_st_panel, 0);
    lv_obj_add_style(b, &ui_st_frame_sec, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_size(b, 200, 52);
    lv_obj_center(b);
    lv_obj_t *t = ui_label(b, &ui_st_mono_alert, "NO IMU DATA");
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_t *h = ui_label(b, &ui_st_mono_dim, "QMI8658 / I2C0 SILENT");
    lv_obj_align(h, LV_ALIGN_BOTTOM_MID, 0, -8);
    return b;
}

static void show(lv_obj_t *o, bool on)
{
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

/* swap the one theme style an object carries (kept in user_data) */
static void set_style(lv_obj_t *o, lv_style_t *st)
{
    lv_style_t *cur = lv_obj_get_user_data(o);
    if (cur == st) return;
    if (cur) lv_obj_remove_style(o, cur, 0);
    lv_obj_add_style(o, st, 0);
    lv_obj_set_user_data(o, st);
}

static lv_obj_t *round_box(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, lv_style_t *st)
{
    lv_obj_t *o = ui_box(parent);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    set_style(o, st);
    return o;
}

static void fmt_deg(lv_obj_t *l, const char *axis, float v)
{
    ui_label_printf(l, "%s %+.1f\xC2\xB0", axis, (double)v);   /* degree sign: Montserrat has U+00B0 */
}

static void zero_flat_cb(lv_event_t *e)
{
    imu_zero_flat();
    settings_save_imu_zero();
    shell_toast("ZERO STORED");
}

static void zero_edge_cb(lv_event_t *e)
{
    imu_zero_edge();
    settings_save_imu_zero();
    shell_toast("ZERO STORED");
}

static void zero_clr_cb(lv_event_t *e)
{
    imu_zero_reset();
    settings_save_imu_zero();
    shell_toast("ZERO CLEARED");
}

static void rot_cb(lv_event_t *e)
{
    settings_step_imu_mount();
    imu_zero_reset();          /* old zero was taken in the old frame */
    settings_save_imu_zero();
    char t[24];
    snprintf(t, sizeof t, "SENSOR ROT %u", (unsigned)imu_mount() * 90);
    shell_toast(t);
}

static void buttons(lv_obj_t *p, lv_event_cb_t zero)
{
    lv_obj_t *b = ui_btn(p, "ZERO", zero, NULL);
    lv_obj_set_size(b, 70, 28);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 8, -6);
    b = ui_btn(p, "ROT", rot_cb, NULL);
    lv_obj_set_size(b, 70, 28);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -6);
    b = ui_btn(p, "CLR", zero_clr_cb, NULL);
    lv_obj_set_size(b, 70, 28);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
}

/* ------------------------------------------------------------- BUBBLE */

#define VR      92     /* vial radius */
#define BUB     26     /* bubble diameter */
#define VFULL   10.0f  /* degrees at the rim */
static struct { lv_obj_t *root, *vial, *bub, *x, *y, *state, *ns; } B;
static lv_point_t s_bx[2][2];

static void bubble_build(lv_obj_t *p)
{
    track(p, &B.root);
    B.vial = round_box(p, VR * 2, VR * 2, &ui_st_frame);
    lv_obj_align(B.vial, LV_ALIGN_TOP_MID, 0, 8);
    static const float rings[] = { 1.0f, 5.0f };
    for (int i = 0; i < 2; i++) {
        lv_coord_t r = (lv_coord_t)(BUB / 2 + (VR - BUB / 2) * rings[i] / VFULL);
        lv_obj_t *c = round_box(B.vial, r * 2, r * 2, &ui_st_frame_dim);
        lv_obj_center(c);
    }
    s_bx[0][0] = (lv_point_t){ VR, 4 };
    s_bx[0][1] = (lv_point_t){ VR, VR * 2 - 4 };
    s_bx[1][0] = (lv_point_t){ 4, VR };
    s_bx[1][1] = (lv_point_t){ VR * 2 - 4, VR };
    for (int i = 0; i < 2; i++) {
        lv_obj_t *l = lv_line_create(B.vial);
        lv_line_set_points(l, s_bx[i], 2);
        lv_obj_add_style(l, &ui_st_line_dim, 0);
        lv_obj_set_style_line_width(l, 1, 0);
    }
    B.bub = round_box(B.vial, BUB, BUB, &ui_st_fill_sec);
    lv_obj_set_style_bg_opa(B.bub, LV_OPA_80, 0);

    B.x = ui_label(p, &ui_st_text, "");
    lv_obj_set_style_text_font(B.x, UI_FONT_BIG, 0);
    lv_obj_set_pos(B.x, 14, 2 * VR + 18);
    B.y = ui_label(p, &ui_st_text, "");
    lv_obj_set_style_text_font(B.y, UI_FONT_BIG, 0);
    lv_obj_align(B.y, LV_ALIGN_TOP_RIGHT, -14, 2 * VR + 18);
    B.state = ui_label(p, &ui_st_mono, "");
    lv_obj_align(B.state, LV_ALIGN_TOP_MID, 0, 2 * VR + 46);
    buttons(p, zero_flat_cb);
    B.ns = nosensor_banner(p);
}

static void bubble_update(void)
{
    float k = (VR - BUB / 2) / VFULL;
    float dx = clampf(-I.roll_deg, -VFULL, VFULL) * k;   /* bubble rises to the high side */
    float dy = clampf(I.pitch_deg, -VFULL, VFULL) * k;
    float m = sqrtf(dx * dx + dy * dy), lim = VR - BUB / 2;
    if (m > lim) { dx *= lim / m; dy *= lim / m; }
    lv_obj_set_pos(B.bub, (lv_coord_t)lroundf(VR - BUB / 2 + dx), (lv_coord_t)lroundf(VR - BUB / 2 + dy));
    bool level = I.ok && fabsf(I.roll_deg) < LEVEL_OK_DEG && fabsf(I.pitch_deg) < LEVEL_OK_DEG;
    set_style(B.bub, level ? &ui_st_fill_pri : &ui_st_fill_sec);
    fmt_deg(B.x, "X", I.roll_deg);
    fmt_deg(B.y, "Y", I.pitch_deg);
    if (level) { set_style(B.state, &ui_st_mono_ok); lv_label_set_text(B.state, ">> LEVEL <<"); }
    else { set_style(B.state, &ui_st_mono_dim); ui_label_printf(B.state, "TILT %.1f DEG", (double)I.tilt_deg); }
    show(B.ns, !I.ok);
}

/* --------------------------------------------------------------- AXES */

#define TUBE_L  200
#define TUBE_W  34
#define TBUB_L  44
#define TFULL   5.0f
static struct { lv_obj_t *root, *hb, *vb, *hx, *vy, *ns; } A;

static lv_obj_t *tube(lv_obj_t *p, bool horiz, lv_obj_t **bub)
{
    lv_coord_t w = horiz ? TUBE_L : TUBE_W, h = horiz ? TUBE_W : TUBE_L - 40;
    lv_obj_t *t = round_box(p, w, h, &ui_st_frame);
    /* centre marks: bubble length apart */
    for (int s = -1; s <= 1; s += 2) {
        lv_obj_t *m = ui_box(t);
        lv_obj_add_style(m, &ui_st_fill_dim, 0);
        if (horiz) { lv_obj_set_size(m, 2, TUBE_W - 2); lv_obj_align(m, LV_ALIGN_CENTER, s * (TBUB_L / 2 + 2), 0); }
        else { lv_obj_set_size(m, TUBE_W - 2, 2); lv_obj_align(m, LV_ALIGN_CENTER, 0, s * (TBUB_L / 2 + 2)); }
    }
    *bub = round_box(t, horiz ? TBUB_L : TUBE_W - 10, horiz ? TUBE_W - 10 : TBUB_L, &ui_st_fill_sec);
    lv_obj_set_style_bg_opa(*bub, LV_OPA_80, 0);
    lv_obj_center(*bub);
    return t;
}

static void axes_build(lv_obj_t *p)
{
    track(p, &A.root);
    lv_obj_t *h = tube(p, true, &A.hb);
    lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 12);
    A.hx = ui_label(p, &ui_st_text, "");
    lv_obj_set_style_text_font(A.hx, UI_FONT_BIG, 0);
    lv_obj_align(A.hx, LV_ALIGN_TOP_MID, 0, 52);

    lv_obj_t *v = tube(p, false, &A.vb);
    lv_obj_align(v, LV_ALIGN_TOP_LEFT, 40, 86);
    A.vy = ui_label(p, &ui_st_text, "");
    lv_obj_set_style_text_font(A.vy, UI_FONT_BIG, 0);
    lv_obj_align(A.vy, LV_ALIGN_TOP_RIGHT, -24, 140);
    lv_obj_t *n = ui_label(p, &ui_st_mono_dim, "FULL SCALE\n+-5 DEG");
    lv_obj_align(n, LV_ALIGN_TOP_RIGHT, -24, 176);
    buttons(p, zero_flat_cb);
    A.ns = nosensor_banner(p);
}

static void axes_update(void)
{
    float k = (TUBE_L - TBUB_L - 8) / 2.0f / TFULL;
    float kv = (TUBE_L - 40 - TBUB_L - 8) / 2.0f / TFULL;
    lv_obj_align(A.hb, LV_ALIGN_CENTER, (lv_coord_t)lroundf(clampf(-I.roll_deg, -TFULL, TFULL) * k), 0);
    lv_obj_align(A.vb, LV_ALIGN_CENTER, 0, (lv_coord_t)lroundf(clampf(I.pitch_deg, -TFULL, TFULL) * kv));
    set_style(A.hb, I.ok && fabsf(I.roll_deg) < LEVEL_OK_DEG ? &ui_st_fill_pri : &ui_st_fill_sec);
    set_style(A.vb, I.ok && fabsf(I.pitch_deg) < LEVEL_OK_DEG ? &ui_st_fill_pri : &ui_st_fill_sec);
    fmt_deg(A.hx, "X", I.roll_deg);
    fmt_deg(A.vy, "Y", I.pitch_deg);
    show(A.ns, !I.ok);
}

/* -------------------------------------------------------------- CLINO */

#define CR 76
static struct { lv_obj_t *root, *dial, *needle, *ang, *pct, *hint, *hold, *ns; } C;
static lv_point_t s_needle[2];
static lv_point_t s_ticks[12][2];
static bool s_hold;

static void hold_cb(lv_event_t *e)
{
    s_hold = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
}

static void clino_build(lv_obj_t *p)
{
    track(p, &C.root);
    s_hold = false;
    C.dial = round_box(p, CR * 2, CR * 2, &ui_st_frame);
    lv_obj_align(C.dial, LV_ALIGN_TOP_MID, 0, 6);
    for (int i = 0; i < 12; i++) {
        float a = i * 30 * (float)M_PI / 180.0f;
        int in = i % 3 ? CR - 6 : CR - 12;
        s_ticks[i][0] = (lv_point_t){ (lv_coord_t)(CR + in * sinf(a)), (lv_coord_t)(CR - in * cosf(a)) };
        s_ticks[i][1] = (lv_point_t){ (lv_coord_t)(CR + (CR - 1) * sinf(a)), (lv_coord_t)(CR - (CR - 1) * cosf(a)) };
        lv_obj_t *l = lv_line_create(C.dial);
        lv_line_set_points(l, s_ticks[i], 2);
        lv_obj_add_style(l, i % 3 ? &ui_st_line_dim : &ui_st_line_pri, 0);
        lv_obj_set_style_line_width(l, 2, 0);
    }
    C.needle = lv_line_create(C.dial);
    s_needle[0] = s_needle[1] = (lv_point_t){ CR, CR };
    lv_line_set_points(C.needle, s_needle, 2);
    lv_obj_add_style(C.needle, &ui_st_line_sec, 0);
    lv_obj_set_style_line_width(C.needle, 3, 0);
    lv_obj_set_style_line_rounded(C.needle, true, 0);

    C.ang = ui_label(p, &ui_st_big, "");
    lv_obj_align(C.ang, LV_ALIGN_TOP_MID, 0, 2 * CR + 8);
    C.pct = ui_label(p, &ui_st_mono_sec, "");
    lv_obj_align(C.pct, LV_ALIGN_TOP_MID, 0, 2 * CR + 62);
    C.hint = ui_label(p, &ui_st_mono_alert, "STAND ON AN EDGE");
    lv_obj_align(C.hint, LV_ALIGN_TOP_MID, 0, 2 * CR + 62);

    lv_obj_t *b = ui_btn(p, "ZERO", zero_edge_cb, NULL);
    lv_obj_set_size(b, 66, 28);
    lv_obj_align(b, LV_ALIGN_BOTTOM_LEFT, 8, -6);
    C.hold = ui_btn(p, "HOLD", hold_cb, NULL);
    lv_obj_add_flag(C.hold, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_size(C.hold, 66, 28);
    lv_obj_align(C.hold, LV_ALIGN_BOTTOM_MID, 0, -6);
    b = ui_btn(p, "CLR", zero_clr_cb, NULL);
    lv_obj_set_size(b, 66, 28);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
    C.ns = nosensor_banner(p);
}

static void clino_update(void)
{
    show(C.ns, !I.ok);
    if (s_hold) return;
    float e = I.edge_deg > 180 ? I.edge_deg - 360 : I.edge_deg;   /* -180..180 */
    /* plumb needle: gravity = minus the measured vector; screen x = -ax, screen down = +ay */
    float g = sqrtf(I.ax * I.ax + I.ay * I.ay);
    float a = atan2f(-I.ax, I.ay);
    s_needle[1].x = (lv_coord_t)lroundf(CR + (CR - 14) * sinf(a));
    s_needle[1].y = (lv_coord_t)lroundf(CR + (CR - 14) * cosf(a));
    lv_line_set_points(C.needle, s_needle, 2);
    ui_label_printf(C.ang, "%+.1f\xC2\xB0", (double)e);
    bool upright = g > 0.5f;   /* enough gravity in the screen plane */
    show(C.hint, !upright);
    show(C.pct, upright);
    float ae = fabsf(e) > 90 ? 180 - fabsf(e) : fabsf(e);
    if (ae < 89.5f) ui_label_printf(C.pct, "SLOPE %.1f %%   %.0f MM/M", (double)(tanf(ae * (float)M_PI / 180) * 100),
                                    (double)(tanf(ae * (float)M_PI / 180) * 1000));
    else lv_label_set_text(C.pct, "SLOPE VERTICAL");
}

/* --------------------------------------------------------------- app */

static void build(lv_obj_t *p, uint8_t i)
{
    imu_get(&I);
    switch (i) {
    case 0: bubble_build(p); bubble_update(); break;
    case 1: axes_build(p); axes_update(); break;
    default: clino_build(p); clino_update(); break;
    }
}

static void tick(void)
{
    imu_get(&I);
    if (B.root) bubble_update();
    if (A.root) axes_update();
    if (C.root) clino_update();
}

const ui_app_t app_level = { "LEVEL", LV_SYMBOL_SHUFFLE, pages, 3, build, NULL, NULL, tick, &img_icon_level };
