/*
 * Shared live state. Written by service tasks (GNSS, Remote ID, power),
 * read by the UI from its own timers. Plain fields + a sequence counter:
 * readers tolerate a torn read for one frame, nothing here is critical.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { NET_OFF = 0, NET_STA, NET_AP, NET_MODE_COUNT } net_mode_t;

typedef struct {
    /* GNSS */
    uint8_t gps_sats_used;
    uint8_t gps_sats_view;
    uint8_t gps_fix;          /* 0 none, 2 = 2D, 3 = 3D                     */
    float   gps_hacc_m;       /* estimated horizontal accuracy, <0 unknown */
    /* Radio */
    net_mode_t net_mode;
    bool    net_connected;
    bool    rid_scan;         /* Remote ID receiver enabled                */
    bool    demo_mode;        /* inject fictional drones                   */
    uint8_t drones_seen;
    /* Power */
    int     bat_mv;
    int8_t  bat_pct;          /* -1 unknown */
    bool    usb_power;
} app_state_t;

extern volatile app_state_t g_state;

#ifdef __cplusplus
}
#endif
