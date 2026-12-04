/*
 * Placeholder apps: launcher entries + page structure exist now, the real
 * content lands stage by stage (see README "Plan etapów").
 */
#include "../ui_internal.h"

/* ---- DRONE DETECTOR ------------------------------------------------- */
static const char *const dd_pages[] = { "RADAR", "LOG", "RX" };
static void dd_build(lv_obj_t *p, uint8_t i)
{
    static const char *const what[] = {
        "Circular radar: drones + operators from Remote ID (WiFi beacon/NAN + BLE), "
        "range rings with scale outside the circle, table of targets below, tap a row "
        "for all decoded fields. GPS sats + accuracy in the top corners.",
        "History of seen drones: first/last seen, max altitude, closest distance.",
        "Receiver status: channel hopping, packets/s, RSSI, BLE/WiFi split, demo mode.",
    };
    ui_stub_page(p, dd_pages[i], "STAGE 3 - REMOTE ID", what[i]);
}
const ui_app_t app_drone = { "DRONES", LV_SYMBOL_EYE_OPEN, dd_pages, 3, dd_build, NULL, NULL, NULL };

/* ---- LEVEL ------------------------------------------------------------ */
static const char *const lv_pages[] = { "BUBBLE", "AXES", "CLINO" };
static void lvl_build(lv_obj_t *p, uint8_t i)
{
    static const char *const what[] = {
        "Classic two-axis bubble from the QMI8658 accelerometer, with zero calibration.",
        "Two single-axis tube levels (X and Y) with angle readout.",
        "Inclinometer: big angle readout, hold, relative zero.",
    };
    ui_stub_page(p, lv_pages[i], "STAGE 4 - IMU", what[i]);
}
const ui_app_t app_level = { "LEVEL", LV_SYMBOL_SHUFFLE, lv_pages, 3, lvl_build, NULL, NULL, NULL };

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
