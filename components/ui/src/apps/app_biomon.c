/*
 * BIOMONITOR (LARP): fake vitals of the wearer. ECG trace, heart rate,
 * SpO2, body temperature, blood pressure, plus GM buttons that change the
 * scenario: OFF (no patient connected, the default), CALM, STRESS,
 * CRITICAL, FLATLINE. Nothing here is measured.
 */
#include <math.h>
#include <stdio.h>
#include "../ui_internal.h"
#include "../brand/brand.h"

#define ECG_N   116      /* points, 2 px apart */
#define ECG_H   70

typedef enum { M_OFF, M_CALM, M_STRESS, M_CRIT, M_FLAT, M_COUNT } mode_t_;
static const char *const pages[] = { "VITALS" };
static const char *const s_mode_name[M_COUNT] = { "OFF", "CALM", "STRESS", "CRIT", "FLAT" };

static struct {
    lv_obj_t *root, *ecg, *bpm, *vit, *state, *btn[M_COUNT];
    lv_timer_t *tm;
} M;
static lv_point_t s_pts[ECG_N];
static mode_t_ s_mode = M_OFF;
static float s_bpm = 72, s_phase, s_spo2 = 98, s_temp = 36.7f;
static uint32_t s_seed = 0xB10;

static float frand(void)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return (s_seed >> 8) / 16777216.0f;
}

/* one heartbeat, phase 0..1 -> -1..1 (P, QRS, T waves) */
static float ecg(float ph)
{
    float v = 0;
    v += 0.12f * expf(-powf((ph - 0.12f) / 0.025f, 2));          /* P   */
    v -= 0.15f * expf(-powf((ph - 0.235f) / 0.008f, 2));         /* Q   */
    v += 1.00f * expf(-powf((ph - 0.25f) / 0.010f, 2));          /* R   */
    v -= 0.25f * expf(-powf((ph - 0.27f) / 0.010f, 2));          /* S   */
    v += 0.25f * expf(-powf((ph - 0.45f) / 0.045f, 2));          /* T   */
    return v;
}

static void null_on_delete(lv_event_t *e)
{
    if (M.tm) lv_timer_del(M.tm);
    M.tm = NULL;
    M.root = NULL;
}

static void ecg_timer(lv_timer_t *t)
{
    /* 25 ms per sample, 2 px per sample: ~1.45 s across the screen */
    for (int i = 0; i < ECG_N - 1; i++) s_pts[i].y = s_pts[i + 1].y;
    float v = 0;
    static uint8_t s_flat_n;
    if (s_mode == M_OFF) {
        s_flat_n = 0;           /* leads off: dead line, no noise, silent */
    } else if (s_mode == M_FLAT) {
        if (s_flat_n++ % 40 == 0) ui_sfx(SND_FLAT);   /* 1 s tone, repeated */
    } else {
        s_flat_n = 0;
        float prev = s_phase;
        s_phase += s_bpm / 60.0f * 0.025f;
        if (prev < 0.25f && s_phase >= 0.25f) ui_sfx(SND_BEAT);   /* R peak */
        if (s_phase >= 1) s_phase -= 1;
        v = ecg(s_phase);
        if (s_mode == M_CRIT) v = v * 0.7f + (frand() - 0.5f) * 0.25f;   /* noisy, arrhythmic */
    }
    if (s_mode != M_OFF) v += (frand() - 0.5f) * 0.03f;
    s_pts[ECG_N - 1].y = (lv_coord_t)(ECG_H / 2 + 6 - v * (ECG_H / 2 - 4));
    lv_line_set_points(M.ecg, s_pts, ECG_N);
}

static void set_mode(mode_t_ m)
{
    s_mode = m;
    if (!M.root) return;
    for (int i = 0; i < M_COUNT; i++) {
        if (i == (int)s_mode) lv_obj_add_state(M.btn[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(M.btn[i], LV_STATE_CHECKED);
    }
}

static void mode_cb(lv_event_t *e) { set_mode((mode_t_)(uintptr_t)lv_event_get_user_data(e)); }

/* simulator: 0 OFF, 1 CALM, 2 STRESS, 3 CRIT, 4 FLAT */
void ui_debug_biomon_mode(int m) { if (m >= 0 && m < M_COUNT) set_mode((mode_t_)m); }

static void build(lv_obj_t *p, uint8_t i)
{
    M.root = p;
    lv_obj_add_event_cb(p, null_on_delete, LV_EVENT_DELETE, NULL);
    lv_obj_t *h = ui_header(p, "BIOMONITOR // WEARER");
    lv_obj_set_pos(h, 6, 4);
    lv_obj_set_width(h, UI_W - 12);

    lv_obj_t *box = ui_box(p);
    lv_obj_add_style(box, &ui_st_frame_dim, 0);
    lv_obj_set_size(box, 236, ECG_H + 12);
    lv_obj_set_pos(box, 2, 24);
    for (int k = 0; k < ECG_N; k++) s_pts[k] = (lv_point_t){ (lv_coord_t)(2 + k * 2), ECG_H / 2 + 6 };
    M.ecg = lv_line_create(box);
    lv_line_set_points(M.ecg, s_pts, ECG_N);
    lv_obj_add_style(M.ecg, &ui_st_line_sec, 0);
    lv_obj_set_style_line_width(M.ecg, 2, 0);

    lv_obj_t *l = ui_label(p, &ui_st_mono_dim, "HR  BPM");
    lv_obj_set_pos(l, 10, 112);
    M.bpm = ui_label(p, &ui_st_big, "");
    lv_obj_set_pos(M.bpm, 8, 122);
    M.vit = ui_label(p, &ui_st_mono, "");
    lv_obj_set_pos(M.vit, 128, 116);
    lv_obj_set_style_text_line_space(M.vit, 6, 0);
    M.state = ui_label(p, &ui_st_mono_ok, "");
    lv_obj_set_pos(M.state, 10, 186);

    l = ui_label(p, &ui_st_mono_dim, "SCENARIO (GM)");
    lv_obj_set_pos(l, 10, 210);
    lv_obj_t *row = ui_box(p);
    lv_obj_set_size(row, UI_W - 8, 28);
    lv_obj_set_pos(row, 4, 224);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int k = 0; k < M_COUNT; k++) {
        M.btn[k] = ui_btn(row, s_mode_name[k], mode_cb, (void *)(uintptr_t)k);
        lv_obj_set_size(M.btn[k], LV_SIZE_CONTENT, 28);
        lv_obj_set_style_pad_hor(M.btn[k], 5, 0);
        if (k == (int)s_mode) lv_obj_add_state(M.btn[k], LV_STATE_CHECKED);
    }
    M.tm = lv_timer_create(ecg_timer, 25, NULL);
}

static void tick(void)
{
    if (!M.root) return;
    static const char *const st[M_COUNT] = { "NO PATIENT - LEADS OFF", "STATUS: NOMINAL",
                                             "STATUS: ELEVATED - ADRENALINE",
                                             "!! CRITICAL - MEDEVAC REQUESTED", "!! NO PULSE - FLATLINE" };
    lv_label_set_text(M.state, st[s_mode]);
    lv_obj_remove_style(M.state, &ui_st_mono_ok, 0);
    lv_obj_remove_style(M.state, &ui_st_mono_alert, 0);
    lv_obj_remove_style(M.state, &ui_st_mono_sec, 0);
    lv_obj_remove_style(M.state, &ui_st_mono_dim, 0);
    lv_obj_add_style(M.state, s_mode == M_OFF ? &ui_st_mono_dim : s_mode == M_CALM ? &ui_st_mono_ok
                            : s_mode == M_STRESS ? &ui_st_mono_sec : &ui_st_mono_alert, 0);

    if (s_mode == M_OFF) {   /* no sensors attached: nothing to show, values reset */
        s_bpm = 72; s_spo2 = 98; s_temp = 36.7f;
        lv_label_set_text(M.bpm, "---");
        lv_label_set_text(M.vit, "SPO2  --- %\nTEMP  --.- C\nBP    ---/--\nRESP  -- /MIN");
        return;
    }
    static const float target[M_COUNT] = { 0, 72, 128, 158, 0 };
    s_bpm += (target[s_mode] + (frand() - 0.5f) * 6 - s_bpm) * 0.05f;
    float spo2_t = s_mode == M_CALM ? 98 : s_mode == M_STRESS ? 96 : s_mode == M_CRIT ? 84 : 0;
    s_spo2 += (spo2_t - s_spo2) * 0.03f;
    float temp_t = s_mode == M_CRIT ? 38.9f : s_mode == M_FLAT ? 35.1f : s_mode == M_STRESS ? 37.2f : 36.7f;
    s_temp += (temp_t - s_temp) * 0.01f;
    int sys = (int)(s_mode == M_FLAT ? 0 : 90 + s_bpm * 0.35f);
    int dia = (int)(s_mode == M_FLAT ? 0 : 55 + s_bpm * 0.15f);

    if (s_mode == M_FLAT) lv_label_set_text(M.bpm, "---");
    else ui_label_printf(M.bpm, "%3d", (int)lroundf(s_bpm));
    ui_label_printf(M.vit, "SPO2 %3.0f %%\nTEMP %4.1f C\nBP   %d/%d\nRESP %2d /MIN",
                    (double)s_spo2, (double)s_temp, sys, dia,
                    s_mode == M_FLAT ? 0 : (int)(12 + s_bpm / 12));
}

const ui_app_t app_biomon = { "BIOMON", LV_SYMBOL_CHARGE, pages, 1, build, NULL, NULL, tick, &img_icon_biomon };
