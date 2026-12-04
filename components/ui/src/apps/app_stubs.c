/*
 * Placeholder apps: launcher entries + page structure exist now, the real
 * content lands stage by stage (see README "Plan etapów").
 */
#include "../ui_internal.h"

/* ---- FAKE: DATA COPY / DECODER --------------------------------------- */
static const char *const one_page[] = { "MAIN" };
static void copy_build(lv_obj_t *p, uint8_t i)
{
    ui_stub_page(p, "DATA COPY", "STAGE 5 - LARP",
                 "Enter duration, confirm, progress bar with fake file names and transfer rate.");
}
const ui_app_t app_copy = { "COPY", LV_SYMBOL_DOWNLOAD, one_page, 1, copy_build, NULL, NULL, NULL };

static void dec_build(lv_obj_t *p, uint8_t i)
{
    ui_stub_page(p, "DECODER", "STAGE 5 - LARP",
                 "Enter duration, confirm, scrolling hex + key cracking animation, ACCESS GRANTED.");
}
const ui_app_t app_decoder = { "DECODE", LV_SYMBOL_KEYBOARD, one_page, 1, dec_build, NULL, NULL, NULL };
