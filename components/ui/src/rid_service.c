/*
 * Glue between settings / GNSS and the Remote ID core: switches the radios,
 * feeds the demo fleet, keeps the own position and the active-drone count.
 * Lives in the UI because it only needs g_state + portable APIs; runs on
 * the LVGL timer, so no extra task and no locking against the UI.
 */
#include "ui_internal.h"
#include "hal.h"
#include "gnss.h"
#include "rid.h"

#define DEMO_LAT 52.2318   /* Warsaw, Plac Defilad: centre without a GNSS fix */
#define DEMO_LON 21.0060

static bool s_radio_on, s_radio_known;
static bool s_demo_was_on;
static uint32_t s_last_demo_ms;

bool rid_service_center(double *lat, double *lon)
{
    gnss_data_t g;
    gnss_get(&g);
    if (g.link && g.valid && g.fix >= 2) {
        *lat = g.lat;
        *lon = g.lon;
        return true;
    }
    *lat = DEMO_LAT;
    *lon = DEMO_LON;
    return false;
}

void rid_service_tick(void)
{
    if (!s_radio_known || s_radio_on != g_state.rid_scan) {
        s_radio_known = true;
        s_radio_on = g_state.rid_scan;
        hal_rid_radio(s_radio_on);
    }

    double lat, lon;
    bool fix = rid_service_center(&lat, &lon);
    rid_set_own(fix || g_state.demo_mode, !fix, lat, lon);

    uint32_t now = rid_now_ms();
    if (g_state.demo_mode) {
        if (!s_demo_was_on || now - s_last_demo_ms >= 1000) {
            s_last_demo_ms = now;
            rid_demo_step(lat, lon, now);
        }
    } else if (s_demo_was_on) {
        rid_drop_demo();
    }
    s_demo_was_on = g_state.demo_mode;

    static rid_drone_t d[RID_MAX_DRONES];   /* not on the LVGL task stack */
    int n = rid_get(d, RID_MAX_DRONES), act = 0;
    for (int i = 0; i < n; i++) act += rid_is_active(&d[i]);
    /* beep when a new drone shows up (not for the first count after start) */
    static int s_prev_act = -1;
    static uint32_t s_last_alert_ms;
    if (s_prev_act >= 0 && act > s_prev_act && now - s_last_alert_ms >= 3000) {
        s_last_alert_ms = now;
        ui_sfx(SND_ALERT);
    }
    s_prev_act = act;
    g_state.drones_seen = (uint8_t)act;
}
