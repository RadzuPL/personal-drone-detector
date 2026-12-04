/*
 * Fictional fleet for LARP / showroom use. Every frame goes through the
 * real encoder and decoder, so demo mode also exercises the RID stack.
 * IDs carry "SIM" so a screenshot never passes for a real detection.
 */
#include <math.h>
#include <string.h>
#include "rid.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    const char *id, *op_id, *self;
    uint8_t ua_type;
    float orbit_m;       /* path radius                          */
    float cx_m, cy_m;    /* path centre offset from own position */
    float period_s;      /* one lap                              */
    float alt_m, alt_swing_m;
    float op_x_m, op_y_m;
    float phase;
    uint8_t status;
} demo_t;

static const demo_t s_fleet[] = {
    { "CPL7SIM0000A11", "POL-OP-SIM-0042", "NIGHT PATROL 7",   2, 180, -120,  90, 140, 60,  15,  -40,  60, 0.0f, 2 },
    { "CPL7SIM0000B07", "POL-OP-SIM-0108", "SURVEY GRID B",    2, 420,  260, -150, 300, 110, 25,  300, -40, 1.7f, 2 },
    { "MDX3SIM44120",   "POL-OP-SIM-0777", "MEDEVAC 12",       4, 900, -300,  600, 420, 140, 10, -900, 400, 3.1f, 2 },
    { "UNK0SIM9F3E2",   "",                "",                 2,  90,  640,  520,  60, 35,  20,  700, 650, 4.4f, 3 },
};
#define FLEET_N (int)(sizeof(s_fleet) / sizeof(s_fleet[0]))

static void offset(double lat, double lon, float east_m, float north_m, double *olat, double *olon)
{
    *olat = lat + north_m / 111320.0;
    *olon = lon + east_m / (111320.0 * cos(lat * M_PI / 180.0));
}

void rid_demo_step(double lat, double lon, uint32_t now_ms)
{
    float t = now_ms / 1000.0f;
    for (int i = 0; i < FLEET_N; i++) {
        const demo_t *f = &s_fleet[i];
        float w = 2 * (float)M_PI / f->period_s;
        float a = f->phase + w * t;
        float e = f->cx_m + f->orbit_m * cosf(a);
        float n = f->cy_m + f->orbit_m * sinf(a);
        /* velocity of a counter-clockwise orbit: tangent */
        float ve = -f->orbit_m * w * sinf(a), vn = f->orbit_m * w * cosf(a);
        float spd = sqrtf(ve * ve + vn * vn);
        float trk = atan2f(ve, vn) * 180.0f / (float)M_PI;
        if (trk < 0) trk += 360;
        float h = f->alt_m + f->alt_swing_m * sinf(a * 0.5f);
        float vs = f->alt_swing_m * 0.5f * w * cosf(a * 0.5f);

        double dlat, dlon, olat, olon;
        offset(lat, lon, e, n, &dlat, &dlon);
        offset(lat, lon, f->op_x_m, f->op_y_m, &olat, &olon);

        uint8_t msgs[5][RID_MSG_SIZE];
        int k = 0;
        rid_encode_basic_id(msgs[k++], 1, f->ua_type, f->id);
        rid_encode_location(msgs[k++], f->status, dlat, dlon, 110.0f + h, h, spd, vs, trk);
        rid_encode_system(msgs[k++], olat, olon, 110.0f);
        if (f->self[0]) rid_encode_self_id(msgs[k++], f->self);
        if (f->op_id[0]) rid_encode_operator_id(msgs[k++], f->op_id);

        uint8_t pack[3 + 5 * RID_MSG_SIZE];
        int len = rid_encode_pack(pack, (const uint8_t (*)[RID_MSG_SIZE])msgs, k);

        float dist = sqrtf(e * e + n * n);
        int rssi = -40 - (int)(20.0f * log10f(dist > 1 ? dist : 1) * 0.9f);
        if (rssi < -98) rssi = -98;
        const uint8_t mac[6] = { 0x02, 0xC9, 0x01, 0x5D, 0x00, (uint8_t)(i + 1) };
        rid_decode(mac, RID_TR_DEMO, (int8_t)rssi, pack, len);
    }
}
