#include <math.h>
#include <string.h>
#include "imu.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define LOCK()   taskENTER_CRITICAL(&s_mux)
#define UNLOCK() taskEXIT_CRITICAL(&s_mux)
#include "esp_timer.h"
static uint32_t default_clock(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
#else
#define LOCK()
#define UNLOCK()
static uint32_t s_fake_ms;
static uint32_t default_clock(void) { return s_fake_ms; }
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define R2D (180.0f / (float)M_PI)
#define ALPHA 0.15f          /* EMA at 50 Hz: ~0.3 s time constant */
#define STALE_MS 500

static uint32_t (*s_now)(void) = default_clock;
static float s_ax, s_ay, s_az = 1.0f, s_temp;
static bool s_have;
static uint32_t s_last_ms, s_samples;
static float s_z_roll, s_z_pitch, s_z_edge;

void imu_set_clock(uint32_t (*now_ms)(void)) { s_now = now_ms ? now_ms : default_clock; }

void imu_feed(float ax, float ay, float az)
{
    if (!isfinite(ax) || !isfinite(ay) || !isfinite(az)) return;
    LOCK();
    if (!s_have) { s_ax = ax; s_ay = ay; s_az = az; s_have = true; }
    else {
        s_ax += ALPHA * (ax - s_ax);
        s_ay += ALPHA * (ay - s_ay);
        s_az += ALPHA * (az - s_az);
    }
    s_last_ms = s_now();
    s_samples++;
    UNLOCK();
}

static volatile uint8_t s_mount;

void imu_set_mount(uint8_t q) { s_mount = q & 3; }
uint8_t imu_mount(void) { return s_mount; }

void imu_feed_mounted(float ax, float ay, float az)
{
    /* one clockwise quarter turn of the reading on screen: (x, y) -> (y, -x) */
    for (uint8_t i = 0; i < s_mount; i++) {
        float t = ax;
        ax = ay;
        ay = -t;
    }
    imu_feed(ax, ay, az);
}

void imu_feed_temp(float c) { LOCK(); s_temp = c; UNLOCK(); }

static float wrap180(float a)
{
    while (a > 180.0f) a -= 360.0f;
    while (a <= -180.0f) a += 360.0f;
    return a;
}

static void raw_angles(float ax, float ay, float az, float *roll, float *pitch, float *edge)
{
    /* The accelerometer reads the reaction to gravity: flat, screen up = (0,0,+1 g).
     * Right edge down makes +X point partly down, so ax goes negative. */
    *roll = atan2f(-ax, sqrtf(ay * ay + az * az)) * R2D;
    *pitch = atan2f(-ay, sqrtf(ax * ax + az * az)) * R2D;
    /* upright on the bottom edge = (0,+1,0); clockwise rotation = positive */
    *edge = atan2f(-ax, ay) * R2D;
}

void imu_get(imu_data_t *o)
{
    memset(o, 0, sizeof(*o));
    LOCK();
    float ax = s_ax, ay = s_ay, az = s_az;
    bool have = s_have;
    uint32_t last = s_last_ms;
    o->samples = s_samples;
    o->temp_c = s_temp;
    float zr = s_z_roll, zp = s_z_pitch, ze = s_z_edge;
    UNLOCK();
    o->ok = have && (uint32_t)(s_now() - last) < STALE_MS;
    o->ax = ax; o->ay = ay; o->az = az;
    float r, p, e;
    raw_angles(ax, ay, az, &r, &p, &e);
    o->roll_deg = r - zr;
    o->pitch_deg = p - zp;
    float g = sqrtf(ax * ax + ay * ay + az * az);
    o->tilt_deg = g > 0.01f ? acosf(fminf(1.0f, fabsf(az) / g)) * R2D : 0;
    float ed = wrap180(e - ze);
    o->edge_deg = ed < 0 ? ed + 360.0f : ed;
}

void imu_zero_flat(void)
{
    float r, p, e;
    LOCK();
    raw_angles(s_ax, s_ay, s_az, &r, &p, &e);
    s_z_roll = r; s_z_pitch = p;
    UNLOCK();
}

void imu_zero_edge(void)
{
    float r, p, e;
    LOCK();
    raw_angles(s_ax, s_ay, s_az, &r, &p, &e);
    s_z_edge = e;
    UNLOCK();
}

void imu_zero_reset(void) { LOCK(); s_z_roll = s_z_pitch = s_z_edge = 0; UNLOCK(); }

void imu_get_zero(int32_t *r, int32_t *p, int32_t *e)
{
    LOCK();
    *r = (int32_t)lrintf(s_z_roll * 100); *p = (int32_t)lrintf(s_z_pitch * 100); *e = (int32_t)lrintf(s_z_edge * 100);
    UNLOCK();
}

void imu_set_zero(int32_t r, int32_t p, int32_t e)
{
    /* sanity: a zero beyond 15 deg (flat) is a mistake, not a calibration */
    LOCK();
    s_z_roll = fabsf(r / 100.0f) <= 15 ? r / 100.0f : 0;
    s_z_pitch = fabsf(p / 100.0f) <= 15 ? p / 100.0f : 0;
    s_z_edge = fabsf(wrap180(e / 100.0f)) <= 15 ? wrap180(e / 100.0f) : 0;
    UNLOCK();
}
