/*
 * QMI8658 reader (accelerometer only, 4 g, ~117 Hz ODR, polled at 50 Hz).
 * Axis convention check: board flat, screen up, the LEVEL page shows ~0/0;
 * lift the right edge and roll goes negative (bubble moves right, to the
 * high side). Mapping verified on the Waveshare 2.8 (v0.1.12).
 */
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "imu.h"

static const char *TAG = "imu";

/* sensor -> board frame (see imu.h), before the mount rotation (imu_set_mount,
 * default one quarter turn clockwise). On the first board (v0.1.8) up/down was
 * right and left/right was mirrored: the chip sits turned 180 deg about its
 * X axis relative to the screen, so Y and Z flip together (a real rotation,
 * not a mirror). settings.c applies the fixed 90 deg mount on top. */
#define MAP_X(sx, sy, sz) (sx)
#define MAP_Y(sx, sy, sz) (-(sy))
#define MAP_Z(sx, sy, sz) (-(sz))

#define REG_WHO_AM_I 0x00
#define REG_CTRL1    0x02
#define REG_CTRL2    0x03
#define REG_CTRL5    0x06
#define REG_CTRL7    0x08
#define REG_TEMP_L   0x33
#define WHO_AM_I_VAL 0x05
#define LSB_PER_G    8192.0f   /* +-4 g */

static int s_port;
static uint8_t s_addr;

static esp_err_t wr(uint8_t reg, uint8_t v)
{
    uint8_t b[2] = { reg, v };
    return i2c_master_write_to_device(s_port, s_addr, b, 2, pdMS_TO_TICKS(20));
}

static esp_err_t rd(uint8_t reg, uint8_t *buf, size_t n)
{
    return i2c_master_write_read_device(s_port, s_addr, &reg, 1, buf, n, pdMS_TO_TICKS(20));
}

static bool probe(void)
{
    static const uint8_t addrs[] = { 0x6B, 0x6A };
    for (int i = 0; i < 2; i++) {
        uint8_t id = 0;
        s_addr = addrs[i];
        if (rd(REG_WHO_AM_I, &id, 1) == ESP_OK && id == WHO_AM_I_VAL) {
            ESP_LOGI(TAG, "QMI8658 at 0x%02X", s_addr);
            return true;
        }
    }
    return false;
}

static bool configure(void)
{
    return wr(REG_CTRL1, 0x40) == ESP_OK     /* auto address increment, little endian, osc on */
        && wr(REG_CTRL2, 0x16) == ESP_OK     /* acc +-4 g, ODR ~117 Hz */
        && wr(REG_CTRL5, 0x01) == ESP_OK     /* acc low-pass filter on */
        && wr(REG_CTRL7, 0x01) == ESP_OK;    /* acc enable */
}

static void imu_task(void *arg)
{
    int fails = 0;
    for (;;) {
        uint8_t b[8];
        if (rd(REG_TEMP_L, b, sizeof b) == ESP_OK) {
            fails = 0;
            int16_t t = (int16_t)(b[0] | b[1] << 8);
            float sx = (int16_t)(b[2] | b[3] << 8) / LSB_PER_G;
            float sy = (int16_t)(b[4] | b[5] << 8) / LSB_PER_G;
            float sz = (int16_t)(b[6] | b[7] << 8) / LSB_PER_G;
            imu_feed_mounted(MAP_X(sx, sy, sz), MAP_Y(sx, sy, sz), MAP_Z(sx, sy, sz));
            imu_feed_temp(t / 256.0f);
        } else if (++fails == 50) {
            ESP_LOGW(TAG, "no data for 1 s, re-initialising");
            if (probe()) configure();
            fails = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

bool imu_start(int port, int sda, int scl)
{
    s_port = port;
    i2c_config_t c = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    esp_err_t e = i2c_param_config(port, &c);
    if (e == ESP_OK) e = i2c_driver_install(port, I2C_MODE_MASTER, 0, 0, 0);
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {   /* already installed is fine */
        ESP_LOGE(TAG, "i2c%d: %s", port, esp_err_to_name(e));
        return false;
    }
    if (!probe() || !configure()) {
        ESP_LOGE(TAG, "QMI8658 not found");
        return false;
    }
    xTaskCreate(imu_task, "imu", 3072, NULL, 4, NULL);
    return true;
}
