#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Build the whole UI and start the boot animation. LVGL must be initialised. */
void ui_start(lv_disp_t *disp, bool skip_boot);

/** Feed raw touch samples to the gesture engine (call from the indev read). */
void ui_input_feed(bool pressed, int16_t x, int16_t y);

/** Firmware version string shown in About / boot log. */
void ui_set_version(const char *version);

/* Simulator / test hooks */
void ui_debug_open_app(int index, int page);
void ui_debug_open_quick_panel(bool open);
void ui_debug_drone_detail(int n);
/* LARP job: which 0 copy / 1 decoder / 2 ice, outcome 0 ok / 1 fail / 2 random */
void ui_debug_larp_start(int which, uint32_t seconds, int outcome);
void ui_debug_biomon_mode(int mode);   /* 0 OFF, 1 CALM, 2 STRESS, 3 CRIT, 4 FLAT */   /* DRONES: details of the n-th active target */
int  ui_app_count(void);

#ifdef __cplusplus
}
#endif
