/* Host tests for IMU angle conventions (see imu.h). */
#include <math.h>
#include <stdio.h>
#include "imu.h"

static int fails;
#define NEAR(a, b, e) do { if (fabs((double)(a) - (double)(b)) > (e)) { printf("FAIL %s:%d %s=%f want %f\n", __FILE__, __LINE__, #a, (double)(a), (double)(b)); fails++; } } while (0)
static uint32_t t;
static uint32_t clk(void) { return t; }
static imu_data_t settle(float x, float y, float z)
{
    for (int i = 0; i < 100; i++) { t += 20; imu_feed(x, y, z); }
    imu_data_t d; imu_get(&d); return d;
}

int main(void)
{
    imu_set_clock(clk);
    const float s = sinf(5 * 3.14159265f / 180), c = cosf(5 * 3.14159265f / 180);
    imu_data_t d = settle(0, 0, 1);
    if (!d.ok) { puts("FAIL ok"); fails++; }
    NEAR(d.roll_deg, 0, 0.01); NEAR(d.pitch_deg, 0, 0.01); NEAR(d.tilt_deg, 0, 0.01);
    d = settle(-s, 0, c);                 /* right edge down 5 deg */
    NEAR(d.roll_deg, 5, 0.05); NEAR(d.pitch_deg, 0, 0.05); NEAR(d.tilt_deg, 5, 0.05);
    d = settle(0, -s, c);                 /* top edge down 5 deg */
    NEAR(d.pitch_deg, 5, 0.05);
    d = settle(0, 1, 0);                  /* upright on bottom edge */
    NEAR(d.edge_deg, 0, 0.05);
    d = settle(-s, c, 0);                 /* rotated clockwise 5 deg */
    NEAR(d.edge_deg, 5, 0.05);
    imu_zero_edge();
    d = settle(-s, c, 0);
    NEAR(d.edge_deg, 0, 0.05);
    d = settle(0, 1, 0);
    NEAR(d.edge_deg, 355, 0.05);
    d = settle(-s, 0, c);
    imu_zero_flat();
    d = settle(-s, 0, c);
    NEAR(d.roll_deg, 0, 0.05);
    int32_t zr, zp, ze; imu_get_zero(&zr, &zp, &ze);
    NEAR(zr, 500, 2); NEAR(ze, 500, 2);
    imu_zero_reset();
    imu_set_zero(4000, 0, 0);             /* 40 deg: rejected */
    imu_get_zero(&zr, &zp, &ze);
    NEAR(zr, 0, 0);
    /* mount rotation, one clockwise quarter turn ((x, y) -> (y, -x)): a reading
     * that showed "top edge down" now shows "right edge down" */
    imu_set_mount(1);
    for (int i = 0; i < 100; i++) { t += 20; imu_feed_mounted(0, -s, c); }
    imu_get(&d);
    NEAR(d.roll_deg, 5, 0.05); NEAR(d.pitch_deg, 0, 0.05);
    imu_set_mount(2);
    for (int i = 0; i < 100; i++) { t += 20; imu_feed_mounted(s, 0, c); }
    imu_get(&d);
    NEAR(d.roll_deg, 5, 0.05);
    imu_set_mount(5);   /* masked to 1 */
    if (imu_mount() != 1) { puts("FAIL mount mask"); fails++; }
    imu_set_mount(0);
    t += 1000;
    imu_get(&d);
    if (d.ok) { puts("FAIL stale"); fails++; }
    printf("imu tests: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails != 0;
}
