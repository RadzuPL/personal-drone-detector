/*
 * LARP "jobs": purely theatrical apps for the game master and players.
 * Shared engine: SETUP (duration mm:ss, presets, outcome OK / FAIL / RANDOM)
 * -> RUN (app visual + progress bar + ETA, ABORT) -> DONE (big verdict).
 * A job keeps running while you are on another app: progress is derived
 * from the start time, the visual just catches up when you come back.
 *
 * Apps: DATA COPY, DECODER, ICE BREAKER.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../ui_internal.h"
#include "../brand/brand.h"

typedef enum { J_SETUP, J_RUN, J_DONE } jstate_t;
typedef enum { OUT_OK, OUT_FAIL, OUT_RANDOM } outcome_t;

struct job;
typedef struct {
    const char *title, *start_txt, *ok_txt, *fail_txt;
    uint16_t default_s;
    void (*build)(struct job *j, lv_obj_t *area);              /* run visual */
    void (*step)(struct job *j, float p, uint32_t ms);          /* 10 Hz */
    void (*finish)(struct job *j, bool ok);
} job_def_t;

typedef struct job {
    const job_def_t *def;
    jstate_t st;
    uint32_t start_ms, dur_ms;
    outcome_t outcome;
    bool result_ok, aborted;
    int16_t end_permille;    /* progress when the job ended */
    uint16_t set_s;
    /* widgets, valid while the page exists */
    lv_obj_t *root, *area, *bar, *pct, *eta, *verdict, *btn, *roll_m, *roll_s, *out_btn[3];
    lv_obj_t *v[8];          /* app visual widgets */
    uint32_t seed;
    uint32_t n;              /* app counter (files, lines...) */
} job_t;

/* ------------------------------------------------------------ helpers */

static uint32_t rnd(job_t *j)
{
    j->seed = j->seed * 1664525u + 1013904223u;
    return j->seed >> 8;
}

static void null_on_delete(lv_event_t *e)
{
    job_t *j = lv_event_get_user_data(e);
    memset(&j->root, 0, offsetof(job_t, seed) - offsetof(job_t, root));
}

static void fmt_mmss(char *b, size_t n, uint32_t s)
{
    snprintf(b, n, "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

static void build_page(job_t *j, lv_obj_t *p);

static void rebuild(job_t *j)
{
    lv_obj_t *p = j->root;
    if (!p) return;
    lv_obj_remove_event_cb_with_user_data(p, null_on_delete, j);
    lv_obj_clean(p);
    memset(&j->root, 0, offsetof(job_t, seed) - offsetof(job_t, root));
    build_page(j, p);
}

/* ------------------------------------------------------------- engine */

static void finish(job_t *j)
{
    j->st = J_DONE;
    uint32_t el = lv_tick_get() - j->start_ms;
    j->end_permille = (int16_t)(el >= j->dur_ms ? 1000 : el * 1000 / j->dur_ms);
    j->result_ok = !j->aborted && (j->outcome == OUT_OK || (j->outcome == OUT_RANDOM && (rnd(j) & 1)));
    ui_sfx(j->result_ok ? SND_OK : SND_FAIL);
    rebuild(j);
}

static void start_cb(lv_event_t *e)
{
    job_t *j = lv_event_get_user_data(e);
    uint32_t s = lv_roller_get_selected(j->roll_m) * 60 + lv_roller_get_selected(j->roll_s);
    if (s == 0) s = 1;
    j->set_s = (uint16_t)s;
    j->dur_ms = s * 1000;
    j->start_ms = lv_tick_get();
    j->seed ^= j->start_ms * 2654435761u;
    j->n = 0;
    j->aborted = false;
    j->st = J_RUN;
    rebuild(j);
}

static void abort_cb(lv_event_t *e)
{
    job_t *j = lv_event_get_user_data(e);
    j->aborted = true;
    finish(j);
}

static void again_cb(lv_event_t *e)
{
    job_t *j = lv_event_get_user_data(e);
    j->st = J_SETUP;
    rebuild(j);
}

static void preset_cb(lv_event_t *e)
{
    job_t *j = lv_obj_get_user_data(lv_event_get_target(e));
    uint32_t s = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    lv_roller_set_selected(j->roll_m, s / 60 > 59 ? 59 : s / 60, LV_ANIM_ON);
    lv_roller_set_selected(j->roll_s, s % 60, LV_ANIM_ON);
}

static void outcome_cb(lv_event_t *e)
{
    job_t *j = lv_obj_get_user_data(lv_event_get_target(e));
    j->outcome = (outcome_t)(uintptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < 3; i++) {
        if (i == (int)j->outcome) lv_obj_add_state(j->out_btn[i], LV_STATE_CHECKED);
        else lv_obj_clear_state(j->out_btn[i], LV_STATE_CHECKED);
    }
}

static lv_obj_t *roller(lv_obj_t *p, int sel)
{
    static char opts[60 * 3 + 1];
    if (!opts[0]) {
        char *o = opts;
        for (int i = 0; i < 60; i++) o += sprintf(o, i ? "\n%02d" : "%02d", i);
    }
    lv_obj_t *r = lv_roller_create(p);
    lv_obj_remove_style_all(r);
    lv_obj_add_style(r, &ui_st_panel, 0);
    lv_obj_add_style(r, &ui_st_title, 0);
    lv_obj_set_style_text_line_space(r, 10, 0);
    lv_obj_set_style_text_align(r, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_style(r, &ui_st_fill_pri, LV_PART_SELECTED);
    lv_obj_set_style_text_color(r, lv_color_black(), LV_PART_SELECTED);
    lv_obj_set_style_text_font(r, UI_FONT_MONO_L, LV_PART_SELECTED);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(r, 3);
    lv_obj_set_width(r, 70);
    lv_roller_set_selected(r, sel, LV_ANIM_OFF);
    return r;
}

static void build_setup(job_t *j, lv_obj_t *p)
{
    lv_obj_t *l = ui_label(p, &ui_st_mono_dim, "DURATION  MM:SS");
    lv_obj_set_pos(l, 10, 26);

    uint32_t s = j->set_s ? j->set_s : j->def->default_s;
    j->roll_m = roller(p, s / 60 > 59 ? 59 : (int)(s / 60));
    lv_obj_set_pos(j->roll_m, 36, 40);
    lv_obj_t *c = ui_label(p, &ui_st_title, ":");
    lv_obj_set_pos(c, 114, 78);
    j->roll_s = roller(p, (int)(s % 60));
    lv_obj_set_pos(j->roll_s, 134, 40);

    static const uint16_t presets[] = { 30, 60, 300, 900 };
    static const char *const pn[] = { "30S", "1M", "5M", "15M" };
    for (int i = 0; i < 4; i++) {
        lv_obj_t *b = ui_btn(p, pn[i], preset_cb, (void *)(uintptr_t)presets[i]);
        lv_obj_set_user_data(b, j);
        lv_obj_set_size(b, 50, 24);
        lv_obj_set_pos(b, 8 + i * 57, 150);
    }

    l = ui_label(p, &ui_st_mono_dim, "RESULT");
    lv_obj_set_pos(l, 10, 184);
    static const char *const on[] = { "SUCCESS", "FAIL", "RANDOM" };
    for (int i = 0; i < 3; i++) {
        j->out_btn[i] = ui_btn(p, on[i], outcome_cb, (void *)(uintptr_t)i);
        lv_obj_set_user_data(j->out_btn[i], j);
        lv_obj_set_size(j->out_btn[i], 72, 24);
        lv_obj_set_pos(j->out_btn[i], 8 + i * 76, 196);
        if (i == (int)j->outcome) lv_obj_add_state(j->out_btn[i], LV_STATE_CHECKED);
    }

    j->btn = ui_btn(p, j->def->start_txt, start_cb, j);
    lv_obj_set_size(j->btn, 224, 36);
    lv_obj_align(j->btn, LV_ALIGN_BOTTOM_MID, 0, -6);
}

static void build_run(job_t *j, lv_obj_t *p)
{
    j->area = ui_box(p);
    lv_obj_set_size(j->area, UI_W - 12, 178);
    lv_obj_set_pos(j->area, 6, 22);
    j->def->build(j, j->area);

    j->bar = lv_bar_create(p);
    lv_obj_remove_style_all(j->bar);
    lv_obj_add_style(j->bar, &ui_st_frame, 0);
    lv_obj_add_style(j->bar, &ui_st_fill_sec, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(j->bar, 3, 0);
    lv_obj_set_size(j->bar, 224, 18);
    lv_obj_set_pos(j->bar, 8, 206);
    lv_bar_set_range(j->bar, 0, 1000);

    j->pct = ui_label(p, &ui_st_title, "");
    lv_obj_set_pos(j->pct, 8, 228);
    j->eta = ui_label(p, &ui_st_mono_dim, "");
    lv_obj_align(j->eta, LV_ALIGN_TOP_RIGHT, -8, 232);

    j->btn = ui_btn(p, "ABORT", abort_cb, j);
    lv_obj_set_size(j->btn, 100, 26);
    lv_obj_align(j->btn, LV_ALIGN_BOTTOM_MID, 0, -6);
}

static void build_done(job_t *j, lv_obj_t *p)
{
    build_run(j, p);
    lv_obj_del(j->btn);
    j->def->step(j, 1.0f, j->dur_ms);
    j->def->finish(j, j->result_ok);
    lv_bar_set_value(j->bar, j->result_ok ? 1000 : j->end_permille, LV_ANIM_OFF);
    lv_label_set_text(j->pct, j->result_ok ? "100%" : "ERR");
    lv_label_set_text(j->eta, "");

    lv_obj_t *v = ui_box(p);
    lv_obj_add_style(v, &ui_st_panel, 0);
    lv_obj_add_style(v, j->result_ok ? &ui_st_frame : &ui_st_frame_sec, 0);
    lv_obj_set_style_bg_opa(v, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(v, 2, 0);
    lv_obj_set_size(v, 232, 60);
    lv_obj_align(v, LV_ALIGN_TOP_MID, 0, 80);
    j->verdict = ui_label(v, j->result_ok ? &ui_st_title : &ui_st_mono_alert, j->result_ok ? j->def->ok_txt : j->def->fail_txt);
    lv_obj_set_style_text_font(j->verdict, UI_FONT_MONO_L, 0);
    lv_obj_center(j->verdict);
    lv_obj_fade_in(v, 300, 0);

    j->btn = ui_btn(p, "AGAIN", again_cb, j);
    lv_obj_set_size(j->btn, 100, 26);
    lv_obj_align(j->btn, LV_ALIGN_BOTTOM_MID, 0, -6);
}

static void build_page(job_t *j, lv_obj_t *p)
{
    j->root = p;
    lv_obj_add_event_cb(p, null_on_delete, LV_EVENT_DELETE, j);
    lv_obj_t *h = ui_header(p, j->def->title);
    lv_obj_set_pos(h, 6, 4);
    lv_obj_set_width(h, UI_W - 12);
    switch (j->st) {
    case J_SETUP: build_setup(j, p); break;
    case J_RUN: build_run(j, p); break;
    case J_DONE: build_done(j, p); break;
    }
}

static void job_tick(job_t *j)
{
    if (j->st != J_RUN) return;
    uint32_t el = lv_tick_get() - j->start_ms;
    if (el >= j->dur_ms) { finish(j); return; }
    if (!j->root) return;
    float p = (float)el / (float)j->dur_ms;
    lv_bar_set_value(j->bar, (int32_t)(p * 1000), LV_ANIM_OFF);
    ui_label_printf(j->pct, "%d%%", (int)(p * 100));
    char t[12];
    fmt_mmss(t, sizeof t, (j->dur_ms - el + 999) / 1000);
    ui_label_printf(j->eta, "ETA %s", t);
    j->def->step(j, p, el);
}

/* ---------------------------------------------------------- DATA COPY */

static const char *const s_dirs[] = { "/corp/hr/", "/sec/cam/", "/fin/q3/", "/rnd/proto/", "/mil/drone/", "/med/bio/", "/net/keys/" };
static const char *const s_files[] = { "payroll", "badge_db", "ledger", "nav_core", "impl_map", "vault_key", "fw_dump", "contacts", "blueprint", "audit_log" };
static const char *const s_ext[] = { ".dat", ".enc", ".bin", ".db", ".tar", ".kdbx" };

static void copy_build(job_t *j, lv_obj_t *a)
{
    j->v[0] = ui_label(a, &ui_st_mono_sec, "SRC  //KTX-VAULT-7/archive\nDST  DD-1:/mnt/sd/loot");
    lv_obj_set_pos(j->v[0], 0, 0);
    j->v[1] = ui_label(a, &ui_st_mono_dim, "");
    lv_obj_set_pos(j->v[1], 0, 28);
    lv_obj_set_style_text_line_space(j->v[1], 3, 0);
    j->v[2] = ui_label(a, &ui_st_mono, "");
    lv_obj_set_pos(j->v[2], 0, 150);
}

static void copy_step(job_t *j, float p, uint32_t ms)
{
    static char lines[7][32];
    uint32_t want = ms / 350;
    while (j->n < want) {
        memmove(lines[0], lines[1], sizeof(lines[0]) * 6);
        snprintf(lines[6], sizeof lines[6], "%s%s%s", s_dirs[rnd(j) % 7], s_files[rnd(j) % 10], s_ext[rnd(j) % 6]);
        j->n++;
    }
    char all[7 * 32 + 8];
    all[0] = 0;
    for (int i = 0; i < 7; i++) {
        strcat(all, lines[i]);
        if (i < 6) strcat(all, "\n");
    }
    lv_label_set_text(j->v[1], all);
    float total = 3.8f;   /* GB */
    float rate = 38.0f + (rnd(j) % 200) / 10.0f;
    ui_label_printf(j->v[2], "%.2f / %.2f GB  %.1f MB/S", (double)(total * p), (double)total, (double)rate);
}

static void copy_finish(job_t *j, bool ok)
{
    if (!ok) lv_label_set_text(j->v[2], "!! LINK LOST - REMOTE CLOSED");
}

static const job_def_t def_copy = { "DATA COPY", "START COPY", "TRANSFER OK", "LINK LOST", 60,
                                    copy_build, copy_step, copy_finish };

/* ------------------------------------------------------------ DECODER */

static void dec_build(job_t *j, lv_obj_t *a)
{
    j->v[0] = ui_label(a, &ui_st_mono_dim, "");
    lv_obj_set_pos(j->v[0], 0, 0);
    lv_obj_set_style_text_line_space(j->v[0], 2, 0);
    lv_obj_t *k = ui_label(a, &ui_st_mono_dim, "KEY // AES-256 / 32 B");
    lv_obj_set_pos(k, 0, 120);
    j->v[1] = ui_label(a, &ui_st_mono_sec, "");
    lv_obj_set_pos(j->v[1], 0, 134);
    j->v[2] = ui_label(a, &ui_st_mono, "");
    lv_obj_set_pos(j->v[2], 0, 162);
}

static void dec_step(job_t *j, float p, uint32_t ms)
{
    static const char hx[] = "0123456789ABCDEF";
    char dump[11 * 30 + 1], *o = dump;
    for (int r = 0; r < 11; r++) {
        o += sprintf(o, "%04X ", (unsigned)((j->seed >> 4 & 0xFF0) + r * 16));
        for (int c = 0; c < 8; c++) { *o++ = hx[rnd(j) & 15]; *o++ = hx[rnd(j) & 15]; *o++ = ' '; }
        o[-1] = r < 10 ? '\n' : 0;
    }
    lv_label_set_text(j->v[0], dump);
    /* key: 16 bytes shown in two rows, locking in left to right */
    char key[64], *k = key;
    int locked = (int)(p * 16);
    static uint8_t real[16];
    if (j->n == 0) { for (int i = 0; i < 16; i++) real[i] = (uint8_t)rnd(j); j->n = 1; }
    for (int i = 0; i < 16; i++) {
        uint8_t b = i < locked ? real[i] : (uint8_t)rnd(j);
        *k++ = hx[b >> 4]; *k++ = hx[b & 15];
        *k++ = i == 7 ? '\n' : ' ';
    }
    k[-1] = 0;
    lv_label_set_text(j->v[1], key);
    ui_label_printf(j->v[2], "BYTES LOCKED %02d/16  %uK/S", locked, (unsigned)(800 + rnd(j) % 400));
}

static void dec_finish(job_t *j, bool ok)
{
    lv_label_set_text(j->v[2], ok ? "KEY VERIFIED - PAYLOAD OPEN" : "!! CHECKSUM MISMATCH");
}

static const job_def_t def_dec = { "DECODER", "START DECODE", "ACCESS GRANTED", "ACCESS DENIED", 90,
                                   dec_build, dec_step, dec_finish };

/* -------------------------------------------------------- ICE BREAKER */

#define ICE_N 5
static const char *const s_ice_names[ICE_N] = { "PERIMETER WALL", "AUTH DAEMON", "TRACE HOUND", "BLACK ICE", "CORE VAULT" };

static void ice_build(job_t *j, lv_obj_t *a)
{
    j->v[0] = ui_label(a, &ui_st_mono, "");
    lv_obj_set_pos(j->v[0], 0, 0);
    lv_obj_set_style_text_line_space(j->v[0], 8, 0);
    lv_obj_t *t = ui_label(a, &ui_st_mono_dim, "COUNTER-TRACE");
    lv_obj_set_pos(t, 0, 130);
    j->v[1] = lv_bar_create(a);
    lv_obj_remove_style_all(j->v[1]);
    lv_obj_add_style(j->v[1], &ui_st_frame_dim, 0);
    lv_obj_add_style(j->v[1], &ui_st_fill_dim, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(j->v[1], 2, 0);
    lv_obj_set_size(j->v[1], 224, 12);
    lv_obj_set_pos(j->v[1], 0, 144);
    lv_bar_set_range(j->v[1], 0, 100);
    j->v[2] = ui_label(a, &ui_st_mono_alert, "");
    lv_obj_set_pos(j->v[2], 0, 162);
}

static void ice_step(job_t *j, float p, uint32_t ms)
{
    char txt[ICE_N * 32 + 1], *o = txt;
    float per = 1.0f / ICE_N;
    for (int i = 0; i < ICE_N; i++) {
        float lp = (p - i * per) / per;
        char bar[7];
        int f = lp <= 0 ? 0 : lp >= 1 ? 6 : (int)(lp * 6);
        for (int b = 0; b < 6; b++) bar[b] = b < f ? '#' : '.';
        bar[6] = 0;
        o += sprintf(o, "L%d %-15s[%s]%s\n", i + 1, s_ice_names[i], bar, lp >= 1 ? " X" : lp > 0 ? " >" : "");
    }
    o[-1] = 0;
    lv_label_set_text(j->v[0], txt);
    /* the trace creeps up faster than the breach once past half way */
    int tr = (int)(p < 0.5f ? p * 60 : 30 + (p - 0.5f) * 130);
    lv_bar_set_value(j->v[1], tr > 99 ? 99 : tr, LV_ANIM_OFF);
    if (tr > 70 && (ms / 400) % 2) lv_label_set_text(j->v[2], "!! TRACE CLOSING IN");
    else lv_label_set_text(j->v[2], "");
}

static void ice_finish(job_t *j, bool ok)
{
    lv_bar_set_value(j->v[1], ok ? 60 : 100, LV_ANIM_OFF);
    lv_label_set_text(j->v[2], ok ? "ICE DOWN - NO TRACE LOGGED" : "!! LOCATION TRACED");
}

static const job_def_t def_ice = { "ICE BREAKER", "JACK IN", "ICE DOWN", "TRACED", 120,
                                   ice_build, ice_step, ice_finish };

/* --------------------------------------------------------------- apps */

static job_t s_copy = { .def = &def_copy, .seed = 0x1234567u };
static job_t s_dec = { .def = &def_dec, .seed = 0x7654321u };
static job_t s_ice = { .def = &def_ice, .seed = 0xC0FFEEu };

static void larp_tick_all(void)
{
    job_tick(&s_copy);
    job_tick(&s_dec);
    job_tick(&s_ice);
}

static const char *const one_page[] = { "MAIN" };

static void copy_page(lv_obj_t *p, uint8_t i) { build_page(&s_copy, p); job_tick(&s_copy); }
static void dec_page(lv_obj_t *p, uint8_t i) { build_page(&s_dec, p); job_tick(&s_dec); }
static void ice_page(lv_obj_t *p, uint8_t i) { build_page(&s_ice, p); job_tick(&s_ice); }

const ui_app_t app_copy = { "COPY", LV_SYMBOL_DOWNLOAD, one_page, 1, copy_page, NULL, NULL, larp_tick_all, &img_icon_copy };
const ui_app_t app_decoder = { "DECODE", LV_SYMBOL_KEYBOARD, one_page, 1, dec_page, NULL, NULL, larp_tick_all, &img_icon_decoder };
const ui_app_t app_ice = { "ICE", LV_SYMBOL_WARNING, one_page, 1, ice_page, NULL, NULL, larp_tick_all, &img_icon_ice };

/* simulator: start a job with a given duration and outcome */
void ui_debug_larp_start(int which, uint32_t seconds, int outcome)
{
    job_t *j = which == 0 ? &s_copy : which == 1 ? &s_dec : &s_ice;
    j->outcome = (outcome_t)outcome;
    j->set_s = (uint16_t)seconds;
    j->dur_ms = seconds * 1000;
    j->start_ms = lv_tick_get();
    j->n = 0;
    j->aborted = false;
    j->st = J_RUN;
    rebuild(j);
}
