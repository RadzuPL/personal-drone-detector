#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "theme.h"
#include "app_state.h"
#include "brand/brand.h"
#include "hal.h"
#include "snd.h"

#define ui_sfx(id) hal_sound((int)(id))

/* ---- Screen geometry (portrait 240x320) -------------------------------- */
#define UI_W            240
#define UI_H            320
#define UI_STATUS_H     20
#define UI_CONTENT_Y    UI_STATUS_H
#define UI_CONTENT_H    (UI_H - UI_STATUS_H)
#define UI_EDGE_TOP     24      /* touch band that pulls the quick panel   */
#define UI_EDGE_BOTTOM  26      /* touch band that swipes home             */
#define UI_QP_H         232     /* quick panel height                      */

/* ---- App model --------------------------------------------------------- */
typedef struct ui_app {
    const char *name;                 /* short, uppercase: shown in launcher  */
    const char *icon;                 /* LV_SYMBOL_* glyph (fallback)         */
    const char *const *pages;         /* page titles (swipe left/right)       */
    uint8_t page_count;
    void (*build_page)(lv_obj_t *page, uint8_t index);  /* fill a page      */
    void (*on_enter)(void);           /* optional: app opened                 */
    void (*on_leave)(void);           /* optional: app closed                 */
    void (*on_tick)(void);            /* optional: every 100 ms while open    */
    const lv_img_dsc_t *img;          /* optional: launcher icon (alpha, tinted); NULL uses `icon` */
} ui_app_t;

extern const ui_app_t *const ui_apps[];
extern const int ui_apps_n;

/* ---- Shell ------------------------------------------------------------- */
void shell_create(void);
lv_obj_t *shell_screen(void);
void shell_open_app(int index, int page);
void shell_go_home(void);
bool shell_in_app(void);
void shell_page_step(int dir);
void shell_toast(const char *text);

/* ---- Quick panel (pull-down) ------------------------------------------ */
void qp_create(void);
bool qp_is_open(void);
void qp_drag_to(lv_coord_t bottom_y);   /* follow finger: panel bottom edge */
void qp_settle(bool open);             /* animate to open/closed           */
void qp_sync(void);                    /* refresh toggles from settings    */

/* ---- Remote ID service (runs on the shell's 500 ms timer) ------------- */
void rid_service_tick(void);
/* Radar centre: own GNSS position, else the demo default. True = real fix. */
bool rid_service_center(double *lat, double *lon);

/* ---- Gestures ---------------------------------------------------------- */
void gesture_init(void);

/* ---- Boot animation ---------------------------------------------------- */
void boot_run(lv_obj_t *next_screen);

/* ---- Settings (persisted) --------------------------------------------- */
void settings_load(void);
void settings_set_theme(int index);
void settings_set_brightness(uint8_t percent);
uint8_t settings_brightness(void);
void settings_set_demo(bool on);
void settings_set_rid(bool on);
void settings_set_net(net_mode_t mode);
void settings_save_imu_zero(void);
void settings_step_imu_mount(void);       /* sensor mount +90 deg clockwise */
void settings_set_sleep(uint8_t idx);      /* 0 never, 1 = 1 min, 2 = 5 min, 3 = 15 min */
uint8_t settings_sleep_index(void);
uint32_t settings_sleep_ms(void);          /* 0 = never */
void settings_set_sound(uint8_t idx);      /* 0 off, 1 low, 2 mid, 3 high */
uint8_t settings_sound_index(void);
void settings_toggle_mute(void);           /* MUTE <-> last level */
const char *settings_net_name(net_mode_t mode);
const char *ui_version(void);

/* ---- Widget helpers ---------------------------------------------------- */
lv_obj_t *ui_label(lv_obj_t *parent, lv_style_t *style, const char *text);
/* printf into a label; unlike lv_label_set_text_fmt it supports %f */
void ui_label_printf(lv_obj_t *label, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *user);
lv_obj_t *ui_box(lv_obj_t *parent);                   /* transparent container */
lv_obj_t *ui_header(lv_obj_t *parent, const char *text);  /* "// TITLE" + rule */
void ui_stub_page(lv_obj_t *page, const char *title, const char *stage, const char *what);
/* Mark an object (and children) as consuming horizontal drags, so the
 * shell does not treat them as page swipes. Sliders are detected anyway. */
void ui_claim_drag(lv_obj_t *obj);

/* ---- Screen sleep (backlight off, next touch wakes, touch is swallowed) */
void ui_screen_sleep(void);
void boot_debug_freeze_at(uint32_t t_ms);
