/*
 * IMU service: QMI8658 accelerometer on the sensor I2C bus, low-pass
 * filtered, turned into level / inclinometer angles.
 *
 * Board frame used by the UI (portrait, screen up, USB at the bottom):
 *   +X right, +Y towards the top edge, +Z out of the screen.
 * The sensor-to-board axis mapping lives in imu_qmi8658_esp.c and is the
 * first thing to check on real hardware.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool  ok;            /* sensor answered and data is fresh           */
    float ax, ay, az;    /* filtered, in g, board frame                 */
    float roll_deg;      /* flat: right edge down = positive            */
    float pitch_deg;     /* flat: top edge down = positive              */
    float tilt_deg;      /* total angle from horizontal (flat use)      */
    float edge_deg;      /* upright on the bottom edge: clockwise rotation, 0..360 */
    float temp_c;
    uint32_t samples;
} imu_data_t;

void imu_set_clock(uint32_t (*now_ms)(void));

/** Feed one raw sample in g (board frame). Used by the driver and the simulator. */
void imu_feed(float ax, float ay, float az);
void imu_feed_temp(float c);

/** Feed one sample in the driver's frame (after MAP_*): turned by the mount
 *  rotation into the board frame. The ESP driver uses this. */
void imu_feed_mounted(float ax, float ay, float az);
/** Mount rotation in quarter turns clockwise (0..3), seen on the screen. */
void imu_set_mount(uint8_t quarter_turns_cw);
uint8_t imu_mount(void);

/** Snapshot with zero offsets applied to roll/pitch/edge. */
void imu_get(imu_data_t *out);

/** Make the current orientation the new zero (flat: roll+pitch, upright: edge). */
void imu_zero_flat(void);
void imu_zero_edge(void);
void imu_zero_reset(void);
/** Offsets in centidegrees, for persisting by the caller. */
void imu_get_zero(int32_t *roll_cd, int32_t *pitch_cd, int32_t *edge_cd);
void imu_set_zero(int32_t roll_cd, int32_t pitch_cd, int32_t edge_cd);

#ifdef ESP_PLATFORM
/** Install I2C (legacy driver) on `port` and start the 50 Hz reader task. */
bool imu_start(int port, int sda, int scl);
#endif

#ifdef __cplusplus
}
#endif
