/*
 * Open Drone ID (ASTM F3411-22a / ASD-STAN EN 4709-002) decoding.
 *
 * Message layouts follow the opendroneid-core-c reference (25-byte
 * messages, little-endian). Only the fields shown in the UI are decoded;
 * Authentication messages (type 2) are counted but ignored.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rid.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define LOCK()   taskENTER_CRITICAL(&s_mux)
#define UNLOCK() taskEXIT_CRITICAL(&s_mux)
#else
#define LOCK()
#define UNLOCK()
#endif

enum { MT_BASIC = 0, MT_LOCATION = 1, MT_AUTH = 2, MT_SELF = 3, MT_SYSTEM = 4, MT_OPERATOR = 5, MT_PACK = 0xF };
#define PROTO_VER 2
#define MAX_PACK  9            /* spec limit: 9 messages per pack */

static rid_drone_t s_tab[RID_MAX_DRONES];
static rid_stats_t s_stats;
static bool s_own_valid, s_own_demo_only;
static rid_transport_t s_cur_tr;   /* transport of the frame being decoded */
static double s_own_lat, s_own_lon;

/* Several transports of one aircraft usually use different MAC addresses
 * (BLE random address vs Wi-Fi MAC). Merge them on equal UAS ID. */
#define MAX_ALIAS 32
static struct { uint8_t mac[6]; int8_t slot; } s_alias[MAX_ALIAS];

#ifdef ESP_PLATFORM
#include "esp_timer.h"
static uint32_t default_clock(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
#else
static uint32_t s_fake_ms;
static uint32_t default_clock(void) { return s_fake_ms; }
#endif
static uint32_t (*s_now)(void) = default_clock;

void rid_set_clock(uint32_t (*now_ms)(void)) { s_now = now_ms ? now_ms : default_clock; }
uint32_t rid_now_ms(void) { return s_now(); }
bool rid_is_active(const rid_drone_t *d) { return d->used && (uint32_t)(s_now() - d->last_ms) < RID_ACTIVE_MS; }

/* --------------------------------------------------------------- helpers */

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)); }
static inline void wr16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static inline void wr32(uint8_t *p, int32_t v) { uint32_t u = (uint32_t)v; p[0] = u; p[1] = u >> 8; p[2] = u >> 16; p[3] = u >> 24; }

static float dec_alt(const uint8_t *p) { return rd16(p) * 0.5f - 1000.0f; }
static uint16_t enc_alt(float a)
{
    if (a <= -1000.0f) return 0;
    float v = (a + 1000.0f) / 0.5f;
    return v > 65535.0f ? 65535 : (uint16_t)lrintf(v);
}

static void copy_text(char *dst, const uint8_t *src, int n)
{
    int k = 0;
    for (int i = 0; i < n && src[i]; i++)
        dst[k++] = (src[i] >= 0x20 && src[i] < 0x7F) ? (char)src[i] : '?';
    while (k > 0 && dst[k - 1] == ' ') k--;   /* some vendors pad with spaces */
    dst[k] = 0;
}

double rid_distance_m(double lat1, double lon1, double lat2, double lon2)
{
    const double R = 6371000.0, d2r = M_PI / 180.0;
    double dlat = (lat2 - lat1) * d2r, dlon = (lon2 - lon1) * d2r;
    double a = sin(dlat / 2) * sin(dlat / 2) + cos(lat1 * d2r) * cos(lat2 * d2r) * sin(dlon / 2) * sin(dlon / 2);
    return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

double rid_bearing_deg(double lat1, double lon1, double lat2, double lon2)
{
    const double d2r = M_PI / 180.0;
    double y = sin((lon2 - lon1) * d2r) * cos(lat2 * d2r);
    double x = cos(lat1 * d2r) * sin(lat2 * d2r) - sin(lat1 * d2r) * cos(lat2 * d2r) * cos((lon2 - lon1) * d2r);
    double b = atan2(y, x) / d2r;
    return b < 0 ? b + 360 : b;
}

const char *rid_ua_type_name(uint8_t t)
{
    static const char *const n[] = { "NONE", "AEROPLANE", "MULTIROTOR", "GYROPLANE", "VTOL", "ORNITHOPTER",
                                      "GLIDER", "KITE", "BALLOON", "CAPTIVE BALLOON", "AIRSHIP", "PARACHUTE",
                                      "ROCKET", "TETHERED", "GROUND OBST.", "OTHER" };
    return t < 16 ? n[t] : "?";
}

const char *rid_status_name(uint8_t s)
{
    static const char *const n[] = { "UNDECLARED", "GROUND", "AIRBORNE", "EMERGENCY", "RID FAILURE" };
    return s < 5 ? n[s] : "?";
}

const char *rid_transport_name(rid_transport_t t)
{
    static const char *const n[] = { "BT4", "BT5 LR", "WIFI BCN", "WIFI NAN", "DEMO" };
    return t < RID_TR_COUNT ? n[t] : "?";
}

/* ----------------------------------------------------------------- table */

static void slot_reset(rid_drone_t *d)
{
    memset(d, 0, sizeof(*d));
    d->alt_geo_m = d->alt_baro_m = d->height_m = -1000.0f;
    d->speed_ms = d->track_deg = -1.0f;
    d->max_height_m = -1000.0f;
    d->min_dist_m = -1.0f;
}

static void alias_drop_slot(int slot)
{
    for (int i = 0; i < MAX_ALIAS; i++)
        if (s_alias[i].slot == slot + 1) s_alias[i].slot = 0;
}

static void alias_move(int from, int to)
{
    for (int i = 0; i < MAX_ALIAS; i++)
        if (s_alias[i].slot == from + 1) s_alias[i].slot = to + 1;
}

static void alias_set(const uint8_t mac[6], int slot)
{
    int free_i = -1;
    for (int i = 0; i < MAX_ALIAS; i++) {
        if (s_alias[i].slot && !memcmp(s_alias[i].mac, mac, 6)) { s_alias[i].slot = slot + 1; return; }
        if (!s_alias[i].slot && free_i < 0) free_i = i;
    }
    if (free_i < 0) free_i = 0;   /* full: overwrite; worst case a duplicate row */
    memcpy(s_alias[free_i].mac, mac, 6);
    s_alias[free_i].slot = slot + 1;
}

static int find_slot(const uint8_t mac[6], bool create)
{
    for (int i = 0; i < MAX_ALIAS; i++)
        if (s_alias[i].slot && !memcmp(s_alias[i].mac, mac, 6)) return s_alias[i].slot - 1;
    for (int i = 0; i < RID_MAX_DRONES; i++)
        if (s_tab[i].used && !memcmp(s_tab[i].mac, mac, 6)) return i;
    if (!create) return -1;

    int pick = -1;
    for (int i = 0; i < RID_MAX_DRONES; i++)
        if (!s_tab[i].used) { pick = i; break; }
    if (pick < 0) {   /* evict the one heard longest ago */
        pick = 0;
        for (int i = 1; i < RID_MAX_DRONES; i++)
            if ((int32_t)(s_tab[i].last_ms - s_tab[pick].last_ms) < 0) pick = i;
        alias_drop_slot(pick);
    }
    rid_drone_t *d = &s_tab[pick];
    slot_reset(d);
    d->used = true;
    memcpy(d->mac, mac, 6);
    d->first_ms = s_now();
    return pick;
}

static void update_dist(rid_drone_t *d)
{
    if (!s_own_valid || !d->has_loc) return;
    if (s_own_demo_only && s_cur_tr != RID_TR_DEMO) return;
    float dist = (float)rid_distance_m(s_own_lat, s_own_lon, d->lat, d->lon);
    if (d->min_dist_m < 0 || dist < d->min_dist_m) d->min_dist_m = dist;
}

/* ---------------------------------------------------------------- decoder */

static bool dec_one(int *slot, const uint8_t *m)
{
    rid_drone_t *d = &s_tab[*slot];
    switch (m[0] >> 4) {
    case MT_BASIC: {
        char id[RID_ID_LEN + 1];
        copy_text(id, m + 2, RID_ID_LEN);
        if (!id[0]) break;
        /* merge with an entry that already carries this ID under another MAC */
        for (int i = 0; i < RID_MAX_DRONES; i++) {
            if (i == *slot || !s_tab[i].used || strcmp(s_tab[i].uas_id, id)) continue;
            rid_drone_t *o = &s_tab[i];
            if (d->has_loc && (!o->has_loc || (int32_t)(d->last_ms - o->last_ms) > 0)) {
                o->has_loc = true; o->status = d->status; o->lat = d->lat; o->lon = d->lon;
                o->alt_geo_m = d->alt_geo_m; o->alt_baro_m = d->alt_baro_m; o->height_m = d->height_m;
                o->height_ref = d->height_ref; o->speed_ms = d->speed_ms; o->vspeed_ms = d->vspeed_ms;
                o->track_deg = d->track_deg; o->h_acc = d->h_acc; o->v_acc = d->v_acc;
            }
            if (d->has_op && !o->has_op) { o->has_op = true; o->op_lat = d->op_lat; o->op_lon = d->op_lon; o->op_alt_m = d->op_alt_m; }
            if (d->max_height_m > o->max_height_m) o->max_height_m = d->max_height_m;
            if (d->min_dist_m >= 0 && (o->min_dist_m < 0 || d->min_dist_m < o->min_dist_m)) o->min_dist_m = d->min_dist_m;
            if (!o->self_id[0]) strcpy(o->self_id, d->self_id);
            if (!o->operator_id[0]) strcpy(o->operator_id, d->operator_id);
            o->msgs += d->msgs;
            if ((int32_t)(d->first_ms - o->first_ms) < 0) o->first_ms = d->first_ms;
            alias_move(*slot, i);
            alias_set(d->mac, i);
            d->used = false;
            *slot = i;
            d = o;
            break;
        }
        strcpy(d->uas_id, id);
        d->id_type = m[1] >> 4;
        d->ua_type = m[1] & 0x0F;
        return true;
    }
    case MT_LOCATION: {
        int32_t la = rd32(m + 5), lo = rd32(m + 9);
        double lat = la * 1e-7, lon = lo * 1e-7;
        if (lat < -90 || lat > 90 || lon < -180 || lon > 180) return false;
        uint8_t f = m[1];
        d->status = f >> 4;
        d->height_ref = (f >> 2) & 1;
        unsigned dir = m[2] + ((f & 0x02) ? 180u : 0u);
        d->track_deg = dir > 360 ? -1.0f : (float)(dir % 360);
        if (m[3] == 255) d->speed_ms = -1.0f;
        else d->speed_ms = (f & 0x01) ? m[3] * 0.75f + 63.75f : m[3] * 0.25f;
        if (d->speed_ms > 254.0f) d->speed_ms = -1.0f;
        int8_t vs = (int8_t)m[4];
        d->vspeed_ms = vs * 0.5f;
        if (vs == 126) d->vspeed_ms = 0;   /* 63 m/s = unknown */
        d->alt_baro_m = dec_alt(m + 13);
        d->alt_geo_m = dec_alt(m + 15);
        d->height_m = dec_alt(m + 17);
        d->v_acc = m[19] >> 4;
        d->h_acc = m[19] & 0x0F;
        if (la == 0 && lo == 0) return true;   /* no position yet */
        d->has_loc = true;
        d->lat = lat; d->lon = lon;
        float h = d->height_m > -1000.0f ? d->height_m : d->alt_geo_m;
        if (h > d->max_height_m) d->max_height_m = h;
        update_dist(d);
        return true;
    }
    case MT_AUTH:
        return true;
    case MT_SELF:
        copy_text(d->self_id, m + 2, RID_TEXT_LEN);
        return true;
    case MT_SYSTEM: {
        int32_t la = rd32(m + 2), lo = rd32(m + 6);
        if (la || lo) {
            double lat = la * 1e-7, lon = lo * 1e-7;
            if (lat < -90 || lat > 90 || lon < -180 || lon > 180) return false;
            d->has_op = true;
            d->op_lat = lat; d->op_lon = lon;
        }
        d->ua_category = m[17] >> 4;
        d->ua_class = m[17] & 0x0F;
        d->op_alt_m = dec_alt(m + 18);
        return true;
    }
    case MT_OPERATOR:
        copy_text(d->operator_id, m + 2, RID_ID_LEN);
        return true;
    default:
        return false;
    }
    return true;
}

bool rid_decode(const uint8_t mac[6], rid_transport_t tr, int8_t rssi, const uint8_t *msg, int len)
{
    if (!msg || len < RID_MSG_SIZE) return false;
    uint8_t type = msg[0] >> 4;
    const uint8_t *list = msg;
    int n = 1;
    if (type == MT_PACK) {
        if (msg[1] != RID_MSG_SIZE || msg[2] == 0 || msg[2] > MAX_PACK || len < 3 + msg[2] * RID_MSG_SIZE) {
            LOCK(); s_stats.bad++; UNLOCK();
            return false;
        }
        n = msg[2];
        list = msg + 3;
    }

    LOCK();
    s_cur_tr = tr;
    int slot = find_slot(mac, true);
    bool any = false;
    for (int i = 0; i < n; i++) {
        const uint8_t *m = list + i * RID_MSG_SIZE;
        if ((m[0] >> 4) == MT_PACK) continue;   /* no nesting */
        any |= dec_one(&slot, m);
    }
    rid_drone_t *d = &s_tab[slot];
    if (any) {
        d->transport = tr;
        d->rssi = rssi;
        d->last_ms = s_now();
        d->msgs++;
        s_stats.frames[tr]++;
    } else {
        s_stats.bad++;
        if (!d->msgs) { alias_drop_slot(slot); d->used = false; }
    }
    UNLOCK();
    return any;
}

/* ------------------------------------------------------------ transports */

bool rid_parse_ble_adv(const uint8_t mac[6], const uint8_t *data, int len, int8_t rssi, bool ext)
{
    LOCK(); s_stats.ble_adv++; UNLOCK();
    for (int i = 0; i + 1 < len;) {
        int l = data[i];
        if (l == 0) break;
        if (i + 1 + l > len) return false;
        const uint8_t *ad = data + i + 1;
        /* Service Data - 16-bit UUID 0xFFFA (ASTM), app code 0x0D, counter, msg */
        if (ad[0] == 0x16 && l >= 5 + RID_MSG_SIZE && ad[1] == 0xFA && ad[2] == 0xFF && ad[3] == 0x0D)
            return rid_decode(mac, ext ? RID_TR_BLE5 : RID_TR_BLE4, rssi, ad + 5, l - 5);
        i += 1 + l;
    }
    return false;
}

static const uint8_t NAN_SVC_ID[6] = { 0x88, 0x69, 0x19, 0x9D, 0x92, 0x09 };  /* sha256("org.opendroneid.remoteid")[0:6] */

static bool parse_beacon(const uint8_t *src, const uint8_t *ie, int len, int8_t rssi)
{
    for (int i = 0; i + 2 <= len;) {
        int id = ie[i], l = ie[i + 1];
        if (i + 2 + l > len) return false;
        const uint8_t *v = ie + i + 2;
        /* vendor IE: OUI FA:0B:BC (ASD-STAN), type 0x0D, counter, message pack */
        if (id == 0xDD && l >= 5 + 3 + RID_MSG_SIZE && v[0] == 0xFA && v[1] == 0x0B && v[2] == 0xBC && v[3] == 0x0D)
            return rid_decode(src, RID_TR_WIFI_BEACON, rssi, v + 5, l - 5);
        i += 2 + l;
    }
    return false;
}

static bool parse_nan(const uint8_t *src, const uint8_t *p, int len, int8_t rssi)
{
    /* public action (4), vendor specific (9), WFA OUI 50:6F:9A, type 0x13 (NAN) */
    if (len < 6 || p[0] != 0x04 || p[1] != 0x09 || p[2] != 0x50 || p[3] != 0x6F || p[4] != 0x9A || p[5] != 0x13)
        return false;
    for (int i = 6; i + 3 <= len;) {
        int id = p[i], l = rd16(p + i + 1);
        if (i + 3 + l > len) return false;
        const uint8_t *a = p + i + 3;
        /* Service Descriptor Attribute: svc id[6], inst, req inst, ctrl, info len, info */
        if (id == 0x03 && l >= 10 && !memcmp(a, NAN_SVC_ID, 6) && (a[8] & 0x10)) {
            int info = a[9];
            if (10 + info > l || info < 1 + 3 + RID_MSG_SIZE) return false;
            return rid_decode(src, RID_TR_WIFI_NAN, rssi, a + 11, info - 1);   /* skip counter */
        }
        i += 3 + l;
    }
    return false;
}

bool rid_parse_wifi(const uint8_t *f, int len, int8_t rssi)
{
    if (len < 24) return false;
    if ((f[0] & 0x0C) != 0x00) return false;   /* management only */
    LOCK(); s_stats.wifi_mgmt++; UNLOCK();
    uint8_t sub = f[0] >> 4;
    const uint8_t *src = f + 10;
    if (sub == 8 && len > 36) return parse_beacon(src, f + 36, len - 36, rssi);
    if (sub == 13) return parse_nan(src, f + 24, len - 24, rssi);
    return false;
}

/* ---------------------------------------------------------------- access */

int rid_get(rid_drone_t *out, int max)
{
    int n = 0;
    LOCK();
    for (int i = 0; i < RID_MAX_DRONES && n < max; i++)
        if (s_tab[i].used) out[n++] = s_tab[i];
    UNLOCK();
    /* insertion sort, newest first */
    for (int i = 1; i < n; i++) {
        rid_drone_t t = out[i];
        int j = i - 1;
        while (j >= 0 && (int32_t)(t.last_ms - out[j].last_ms) > 0) { out[j + 1] = out[j]; j--; }
        out[j + 1] = t;
    }
    return n;
}

void rid_get_stats(rid_stats_t *out) { LOCK(); *out = s_stats; UNLOCK(); }
void rid_set_channel(uint8_t ch) { LOCK(); s_stats.channel = ch; UNLOCK(); }

void rid_clear(void)
{
    LOCK();
    memset(s_tab, 0, sizeof(s_tab));
    memset(s_alias, 0, sizeof(s_alias));
    uint8_t ch = s_stats.channel;
    memset(&s_stats, 0, sizeof(s_stats));
    s_stats.channel = ch;
    UNLOCK();
}

void rid_set_own(bool valid, bool demo_only, double lat, double lon)
{
    LOCK();
    s_own_valid = valid; s_own_demo_only = demo_only; s_own_lat = lat; s_own_lon = lon;
    UNLOCK();
}

void rid_drop_demo(void)
{
    LOCK();
    for (int i = 0; i < RID_MAX_DRONES; i++)
        if (s_tab[i].used && s_tab[i].transport == RID_TR_DEMO) { alias_drop_slot(i); s_tab[i].used = false; }
    UNLOCK();
}

/* --------------------------------------------------------------- encoder */

static void hdr(uint8_t *m, int type) { memset(m, 0, RID_MSG_SIZE); m[0] = (uint8_t)((type << 4) | PROTO_VER); }

static void put_text(uint8_t *dst, const char *s, int n)
{
    for (int i = 0; i < n && s && s[i]; i++) dst[i] = (uint8_t)s[i];
}

void rid_encode_basic_id(uint8_t *m, uint8_t id_type, uint8_t ua_type, const char *id)
{
    hdr(m, MT_BASIC);
    m[1] = (uint8_t)((id_type << 4) | (ua_type & 0x0F));
    put_text(m + 2, id, RID_ID_LEN);
}

void rid_encode_location(uint8_t *m, uint8_t status, double lat, double lon, float alt_geo,
                         float height, float speed_ms, float vspeed, float track_deg)
{
    hdr(m, MT_LOCATION);
    uint8_t f = (uint8_t)(status << 4);   /* height ref = takeoff */
    unsigned dir;
    if (track_deg < 0) { dir = 181; f |= 0x02; }   /* 361 = unknown */
    else {
        dir = (unsigned)lrintf(track_deg) % 360;
        if (dir >= 180) { dir -= 180; f |= 0x02; }
    }
    m[2] = (uint8_t)dir;
    if (speed_ms < 0) { m[3] = 255; f |= 0x01; }
    else if (speed_ms <= 63.75f) m[3] = (uint8_t)lrintf(speed_ms / 0.25f);
    else { f |= 0x01; float v = (speed_ms - 63.75f) / 0.75f; m[3] = v > 254 ? 254 : (uint8_t)lrintf(v); }
    m[1] = f;
    float vs = vspeed / 0.5f;
    if (vs > 125) vs = 125;
    if (vs < -125) vs = -125;
    m[4] = (uint8_t)(int8_t)lrintf(vs);
    wr32(m + 5, (int32_t)llround(lat * 1e7));
    wr32(m + 9, (int32_t)llround(lon * 1e7));
    wr16(m + 13, enc_alt(alt_geo));     /* no baro: reuse geodetic */
    wr16(m + 15, enc_alt(alt_geo));
    wr16(m + 17, enc_alt(height));
    m[19] = (uint8_t)((4 << 4) | 10);   /* v_acc < 10 m, h_acc < 10 m */
}

void rid_encode_system(uint8_t *m, double op_lat, double op_lon, float op_alt)
{
    hdr(m, MT_SYSTEM);
    m[1] = 0x04 | 0x01;                 /* EU classification, live GNSS operator location */
    wr32(m + 2, (int32_t)llround(op_lat * 1e7));
    wr32(m + 6, (int32_t)llround(op_lon * 1e7));
    wr16(m + 10, 1);                    /* area count */
    m[17] = (uint8_t)((1 << 4) | 2);    /* open category, class C1... close enough */
    wr16(m + 18, enc_alt(op_alt));
}

void rid_encode_self_id(uint8_t *m, const char *text)
{
    hdr(m, MT_SELF);
    put_text(m + 2, text, RID_TEXT_LEN);
}

void rid_encode_operator_id(uint8_t *m, const char *id)
{
    hdr(m, MT_OPERATOR);
    put_text(m + 2, id, RID_ID_LEN);
}

int rid_encode_pack(uint8_t *out, const uint8_t (*msgs)[RID_MSG_SIZE], int n)
{
    if (n > MAX_PACK) n = MAX_PACK;
    out[0] = (MT_PACK << 4) | PROTO_VER;
    out[1] = RID_MSG_SIZE;
    out[2] = (uint8_t)n;
    for (int i = 0; i < n; i++) memcpy(out + 3 + i * RID_MSG_SIZE, msgs[i], RID_MSG_SIZE);
    return 3 + n * RID_MSG_SIZE;
}
