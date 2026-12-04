/*
 * Remote ID receiver core: ASTM F3411 / ASD-STAN EN 4709-002 ("Open Drone
 * ID") message decoding, transport parsing (BLE advertising, Wi-Fi beacon,
 * Wi-Fi NAN) and a table of seen aircraft.
 *
 * Portable: builds on the host for unit tests and the simulator. The radio
 * side (promiscuous Wi-Fi, NimBLE scan) lives in rid_radio_esp.c.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RID_MSG_SIZE     25
#define RID_MAX_DRONES   16
#define RID_ID_LEN       20
#define RID_TEXT_LEN     23
#define RID_ACTIVE_MS    30000   /* not heard for this long = gone from radar */

typedef enum {
    RID_TR_BLE4 = 0,   /* BLE legacy advertising            */
    RID_TR_BLE5,       /* BLE extended / long range (coded) */
    RID_TR_WIFI_BEACON,
    RID_TR_WIFI_NAN,
    RID_TR_DEMO,       /* fictional, generated locally      */
    RID_TR_COUNT
} rid_transport_t;

typedef struct {
    bool     used;
    uint8_t  mac[6];
    rid_transport_t transport;
    int8_t   rssi;
    uint32_t first_ms, last_ms;
    uint32_t msgs;

    /* Basic ID */
    char     uas_id[RID_ID_LEN + 1];
    uint8_t  id_type;        /* 1 serial, 2 CAA reg, 3 UTM, 4 session */
    uint8_t  ua_type;        /* 0 none, 2 multirotor, 1 aeroplane, ... */

    /* Location / vector */
    bool     has_loc;
    uint8_t  status;         /* 0 undeclared, 1 ground, 2 airborne, 3 emergency, 4 RID failure */
    double   lat, lon;
    float    alt_geo_m;      /* -1000 = unknown */
    float    alt_baro_m;
    float    height_m;       /* above takeoff or ground */
    uint8_t  height_ref;     /* 0 takeoff, 1 ground */
    float    speed_ms;       /* horizontal, -1 unknown */
    float    vspeed_ms;
    float    track_deg;      /* -1 unknown */
    uint8_t  h_acc, v_acc;   /* ASTM accuracy enums */

    /* System (operator) */
    bool     has_op;
    double   op_lat, op_lon;
    float    op_alt_m;
    uint8_t  ua_category, ua_class;   /* EU */

    /* Self ID / operator ID */
    char     self_id[RID_TEXT_LEN + 1];
    char     operator_id[RID_ID_LEN + 1];

    /* bookkeeping for the log page */
    float    max_height_m;
    float    min_dist_m;     /* to own position, -1 unknown */
} rid_drone_t;

typedef struct {
    uint32_t frames[RID_TR_COUNT];   /* RID frames decoded per transport */
    uint32_t bad;                    /* RID-looking frames that failed  */
    uint32_t wifi_mgmt;              /* all management frames seen       */
    uint32_t ble_adv;                /* all advertisements seen          */
    uint8_t  channel;
} rid_stats_t;

/* ---- clock / lock (set by platform) ------------------------------------ */
void rid_set_clock(uint32_t (*now_ms)(void));
uint32_t rid_now_ms(void);
/** Heard within RID_ACTIVE_MS. */
bool rid_is_active(const rid_drone_t *d);

/* ---- decoder ------------------------------------------------------------ */
/** Decode one 25-byte message (or message pack) heard from `mac`. */
bool rid_decode(const uint8_t mac[6], rid_transport_t tr, int8_t rssi, const uint8_t *msg, int len);

/** BLE advertising payload (AD structures). `ext` = extended/long range. */
bool rid_parse_ble_adv(const uint8_t mac[6], const uint8_t *data, int len, int8_t rssi, bool ext);

/** Raw 802.11 frame as delivered by promiscuous mode (header included, no FCS). */
bool rid_parse_wifi(const uint8_t *frame, int len, int8_t rssi);

/* ---- table -------------------------------------------------------------- */
/** Copy all known drones (active and expired) into `out`, newest first. */
int  rid_get(rid_drone_t *out, int max);
void rid_get_stats(rid_stats_t *out);
void rid_set_channel(uint8_t ch);
void rid_clear(void);
/** Own position for distance bookkeeping. `demo_only`: the position is the
 *  default demo centre (no GNSS fix), so only demo targets get distances. */
void rid_set_own(bool valid, bool demo_only, double lat, double lon);
/** Remove all demo targets right away (demo mode switched off). */
void rid_drop_demo(void);

/* ---- helpers ------------------------------------------------------------ */
double rid_distance_m(double lat1, double lon1, double lat2, double lon2);
double rid_bearing_deg(double lat1, double lon1, double lat2, double lon2);
const char *rid_ua_type_name(uint8_t t);
const char *rid_status_name(uint8_t s);
const char *rid_transport_name(rid_transport_t t);

/* ---- encoder (demo generator + tests) ----------------------------------- */
void rid_encode_basic_id(uint8_t *m, uint8_t id_type, uint8_t ua_type, const char *id);
void rid_encode_location(uint8_t *m, uint8_t status, double lat, double lon, float alt_geo,
                         float height, float speed_ms, float vspeed, float track_deg);
void rid_encode_system(uint8_t *m, double op_lat, double op_lon, float op_alt);
void rid_encode_self_id(uint8_t *m, const char *text);
void rid_encode_operator_id(uint8_t *m, const char *id);
/** Wrap n messages into a message pack. Returns bytes written. */
int  rid_encode_pack(uint8_t *out, const uint8_t (*msgs)[RID_MSG_SIZE], int n);

/* ---- demo targets ------------------------------------------------------- */
/** Advance the fictional fleet around (lat, lon). Call ~1 Hz. */
void rid_demo_step(double lat, double lon, uint32_t now_ms);

#ifdef ESP_PLATFORM
/** Start/stop Wi-Fi promiscuous + BLE scanning. Safe to call repeatedly. */
void rid_radio_enable(bool on);
#endif

#ifdef __cplusplus
}
#endif
