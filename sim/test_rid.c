/* Host unit tests for the Remote ID decoder and transport parsers. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "rid.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(a, b, eps) CHECK(fabs((double)(a) - (double)(b)) <= (eps))

static uint32_t t_ms = 1000;
static uint32_t clk(void) { return t_ms; }

static const uint8_t MAC1[6] = { 0x60, 0x60, 0x1F, 0x11, 0x22, 0x33 };
static const uint8_t MAC2[6] = { 0xC0, 0xFF, 0xEE, 0x00, 0x00, 0x01 };

static int build_pack(uint8_t *out)
{
    uint8_t m[5][RID_MSG_SIZE];
    rid_encode_basic_id(m[0], 1, 2, "1581F5FHD23BK00A1234");
    rid_encode_location(m[1], 2, 52.2297, 21.0122, 160.5f, 52.0f, 12.25f, -1.5f, 271);
    rid_encode_system(m[2], 52.2300, 21.0100, 110);
    rid_encode_self_id(m[3], "INSPECTION");
    rid_encode_operator_id(m[4], "POL87astrdge12k8");
    return rid_encode_pack(out, (const uint8_t (*)[RID_MSG_SIZE])m, 5);
}

static void check_drone(const rid_drone_t *d)
{
    CHECK(!strcmp(d->uas_id, "1581F5FHD23BK00A1234"));
    CHECK(d->id_type == 1 && d->ua_type == 2);
    CHECK(d->has_loc && d->status == 2);
    NEAR(d->lat, 52.2297, 1e-6);
    NEAR(d->lon, 21.0122, 1e-6);
    NEAR(d->alt_geo_m, 160.5, 0.01);
    NEAR(d->height_m, 52.0, 0.01);
    NEAR(d->speed_ms, 12.25, 0.01);
    NEAR(d->vspeed_ms, -1.5, 0.01);
    NEAR(d->track_deg, 271, 0.01);
    CHECK(d->has_op);
    NEAR(d->op_lat, 52.2300, 1e-6);
    CHECK(!strcmp(d->self_id, "INSPECTION"));
    CHECK(!strcmp(d->operator_id, "POL87astrdge12k8"));
}

static void test_ble(void)
{
    rid_clear();
    /* BLE legacy: one message per advert, 31 bytes, non-connectable (no flags AD) */
    uint8_t m[RID_MSG_SIZE];
    rid_encode_location(m, 2, 52.1, 21.1, 100, 30, 70.0f, 0, 10);   /* > 63.75 m/s: multiplier */
    uint8_t adv[31] = { 1 + 2 + 1 + 1 + RID_MSG_SIZE, 0x16, 0xFA, 0xFF, 0x0D, 0x05 };
    memcpy(adv + 6, m, RID_MSG_SIZE);
    CHECK(rid_parse_ble_adv(MAC1, adv, sizeof(adv), -70, false));
    rid_encode_basic_id(m, 2, 2, "SN-BLE-1");
    memcpy(adv + 6, m, RID_MSG_SIZE);
    CHECK(rid_parse_ble_adv(MAC1, adv, sizeof(adv), -71, false));

    rid_drone_t d[4];
    CHECK(rid_get(d, 4) == 1);
    CHECK(!strcmp(d[0].uas_id, "SN-BLE-1"));
    CHECK(d[0].transport == RID_TR_BLE4 && d[0].rssi == -71);
    NEAR(d[0].speed_ms, 70.0, 0.5);
    NEAR(d[0].track_deg, 10, 0.01);
    CHECK(d[0].msgs == 2);

    /* garbage is rejected and counted */
    uint8_t bad[31];
    memcpy(bad, adv, sizeof(bad));
    bad[6] = 0x72;   /* type 7: undefined */
    CHECK(!rid_parse_ble_adv(MAC2, bad, 31, -80, false));
    CHECK(rid_get(d, 4) == 1);
    rid_stats_t st;
    rid_get_stats(&st);
    CHECK(st.bad == 1 && st.frames[RID_TR_BLE4] == 2 && st.ble_adv == 3);
}

static void test_beacon(void)
{
    rid_clear();
    uint8_t f[256] = { 0x80, 0x00, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    memcpy(f + 10, MAC2, 6);
    memcpy(f + 16, MAC2, 6);
    int p = 36;
    f[p++] = 0x00; f[p++] = 4; memcpy(f + p, "UAV1", 4); p += 4;   /* SSID */
    uint8_t pack[3 + 5 * RID_MSG_SIZE];
    int n = build_pack(pack);
    f[p++] = 0xDD; f[p++] = (uint8_t)(5 + n);
    f[p++] = 0xFA; f[p++] = 0x0B; f[p++] = 0xBC; f[p++] = 0x0D; f[p++] = 0x42;
    memcpy(f + p, pack, n); p += n;
    CHECK(rid_parse_wifi(f, p, -60));
    rid_drone_t d[4];
    CHECK(rid_get(d, 4) == 1);
    CHECK(d[0].transport == RID_TR_WIFI_BEACON);
    CHECK(!memcmp(d[0].mac, MAC2, 6));
    check_drone(&d[0]);

    /* truncated IE must not be read past the end */
    CHECK(!rid_parse_wifi(f, p - 10, -60));
}

static void test_nan(void)
{
    rid_clear();
    uint8_t f[300] = { 0xD0, 0x00, 0, 0, 0x51, 0x6F, 0x9A, 0x01, 0x00, 0x00 };
    memcpy(f + 10, MAC1, 6);
    int p = 24;
    f[p++] = 0x04; f[p++] = 0x09; f[p++] = 0x50; f[p++] = 0x6F; f[p++] = 0x9A; f[p++] = 0x13;
    uint8_t pack[3 + 5 * RID_MSG_SIZE];
    int n = build_pack(pack);
    int info = 1 + n;
    int alen = 6 + 1 + 1 + 1 + 1 + info;
    f[p++] = 0x03; f[p++] = alen & 0xFF; f[p++] = alen >> 8;
    const uint8_t sid[6] = { 0x88, 0x69, 0x19, 0x9D, 0x92, 0x09 };
    memcpy(f + p, sid, 6); p += 6;
    f[p++] = 1; f[p++] = 0; f[p++] = 0x10; f[p++] = (uint8_t)info; f[p++] = 7;
    memcpy(f + p, pack, n); p += n;
    CHECK(rid_parse_wifi(f, p, -55));
    rid_drone_t d[4];
    CHECK(rid_get(d, 4) == 1);
    CHECK(d[0].transport == RID_TR_WIFI_NAN);
    check_drone(&d[0]);
}

static void test_merge_and_expiry(void)
{
    rid_clear();
    uint8_t pack[3 + 5 * RID_MSG_SIZE];
    int n = build_pack(pack);
    CHECK(rid_decode(MAC1, RID_TR_WIFI_BEACON, -60, pack, n));
    t_ms += 500;
    /* same aircraft over BLE with a different address: location first, then ID */
    uint8_t m[RID_MSG_SIZE];
    rid_encode_location(m, 2, 52.2298, 21.0122, 161, 53, 12, 0, 270);
    CHECK(rid_decode(MAC2, RID_TR_BLE5, -80, m, RID_MSG_SIZE));
    rid_drone_t d[4];
    CHECK(rid_get(d, 4) == 2);
    rid_encode_basic_id(m, 1, 2, "1581F5FHD23BK00A1234");
    CHECK(rid_decode(MAC2, RID_TR_BLE5, -80, m, RID_MSG_SIZE));
    CHECK(rid_get(d, 4) == 1);
    NEAR(d[0].lat, 52.2298, 1e-6);   /* fresher BLE position won */
    CHECK(d[0].transport == RID_TR_BLE5);
    CHECK(!strcmp(d[0].self_id, "INSPECTION"));
    /* later frames from either MAC land in the same entry */
    CHECK(rid_decode(MAC2, RID_TR_BLE5, -79, m, RID_MSG_SIZE));
    CHECK(rid_decode(MAC1, RID_TR_WIFI_BEACON, -61, pack, n));
    CHECK(rid_get(d, 4) == 1);
    CHECK(d[0].msgs == 5);   /* every frame of both MACs */

    CHECK(rid_is_active(&d[0]));
    t_ms += RID_ACTIVE_MS + 1;
    CHECK(rid_get(d, 4) == 1);
    CHECK(!rid_is_active(&d[0]));
}

static void test_table_full(void)
{
    rid_clear();
    uint8_t m[RID_MSG_SIZE];
    char id[24];
    for (int i = 0; i < RID_MAX_DRONES + 3; i++) {
        uint8_t mac[6] = { 2, 0, 0, 0, 0, (uint8_t)i };
        snprintf(id, sizeof(id), "ID%02d", i);
        rid_encode_basic_id(m, 1, 2, id);
        t_ms += 10;
        CHECK(rid_decode(mac, RID_TR_BLE4, -70, m, RID_MSG_SIZE));
    }
    rid_drone_t d[RID_MAX_DRONES + 4];
    CHECK(rid_get(d, RID_MAX_DRONES + 4) == RID_MAX_DRONES);
    CHECK(!strcmp(d[0].uas_id, "ID18"));          /* newest first     */
    CHECK(!strcmp(d[RID_MAX_DRONES - 1].uas_id, "ID03"));   /* 0..2 evicted */
}

static void test_demo_and_geo(void)
{
    rid_clear();
    rid_set_own(true, true, 52.2318, 21.0060);
    for (int s = 0; s < 5; s++) { t_ms += 1000; rid_demo_step(52.2318, 21.0060, t_ms); }
    rid_drone_t d[8];
    int n = rid_get(d, 8);
    CHECK(n == 4);
    for (int i = 0; i < n; i++) {
        CHECK(d[i].transport == RID_TR_DEMO && d[i].has_loc && d[i].has_op);
        CHECK(strstr(d[i].uas_id, "SIM") != NULL);
        CHECK(d[i].min_dist_m > 0 && d[i].min_dist_m < 3000);
        CHECK(d[i].speed_ms >= 0);
    }
    /* demo-only centre: a real frame gets no distance */
    uint8_t pk[3 + 5 * RID_MSG_SIZE];
    int pn = build_pack(pk);
    t_ms += 100;
    CHECK(rid_decode(MAC1, RID_TR_BLE4, -70, pk, pn));
    n = rid_get(d, 8);
    CHECK(n == 5 && d[0].transport == RID_TR_BLE4 && d[0].min_dist_m < 0);
    rid_drop_demo();
    CHECK(rid_get(d, 8) == 1);

    NEAR(rid_distance_m(52.0, 21.0, 52.0, 21.0), 0, 1e-6);
    NEAR(rid_distance_m(52.0, 21.0, 52.01, 21.0), 1112, 2);
    NEAR(rid_bearing_deg(52.0, 21.0, 52.01, 21.0), 0, 0.01);
    NEAR(rid_bearing_deg(52.0, 21.0, 52.0, 21.01), 90, 0.1);
}

int main(void)
{
    rid_set_clock(clk);
    test_ble();
    test_beacon();
    test_nan();
    test_merge_and_expiry();
    test_table_full();
    test_demo_and_geo();
    if (fails) { printf("test_rid: %d failure(s)\n", fails); return 1; }
    printf("test_rid: all passed\n");
    return 0;
}
