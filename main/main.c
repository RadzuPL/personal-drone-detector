/*
 * Personal Drone Detector — firmware entry.
 * Board: Waveshare ESP32-S3-Touch-LCD-2.8. UI: LVGL 8.3 (components/ui).
 */
#include "bsp_board.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "app_state.h"
#include "gnss.h"
#include "imu.h"
#include "net.h"
#include "clock.h"
#include "snd.h"
#include "ui.h"

static const char *TAG = "main";

#define PWR_HOLD_OFF_MS 2000

/* Battery + power key housekeeping. Runs outside the LVGL task. */
static void power_task(void *arg)
{
    bool armed = false;         /* key must be released once after boot */
    uint32_t held_ms = 0;
    uint32_t bat_ms = 0;
    for (;;) {
        bool k = bsp_power_key_pressed();
        if (!k) {
            armed = true;
            held_ms = 0;
        } else if (armed) {
            held_ms += 50;
            if (held_ms >= PWR_HOLD_OFF_MS) {
                bsp_power_off();   /* on USB power the board simply stays on */
                held_ms = 0;
                armed = false;
            }
        }
        if ((bat_ms += 50) >= 2000) {
            bat_ms = 0;
            int mv = bsp_battery_mv();
            g_state.bat_mv = mv;
            if (mv > 0) {
                int pct = (mv - 3300) * 100 / (4150 - 3300);   /* rough Li-ion curve */
                g_state.bat_pct = (int8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
            } else {
                g_state.bat_pct = -1;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(bsp_board_init());
    lv_disp_t *disp = bsp_display_start();
    bsp_touch_set_hook(ui_input_feed);

    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "firmware %s", app->version);
    ui_set_version(app->version);

    net_init(app->version);   /* before the UI: it restores the saved network mode */

    if (!snd_start(BSP_PIN_I2S_BCK, BSP_PIN_I2S_WS, BSP_PIN_I2S_DOUT))   /* before the UI: boot sounds */
        ESP_LOGW(TAG, "no sound output");

    bsp_lvgl_lock(0);
    ui_start(disp, false);
    bsp_lvgl_unlock();

    gnss_uart_start(BSP_GNSS_UART, BSP_PIN_GNSS_TX, BSP_PIN_GNSS_RX, 9600);
    if (!imu_start(BSP_I2C_SENS_PORT, BSP_PIN_I2C_SDA, BSP_PIN_I2C_SCL))
        ESP_LOGW(TAG, "IMU unavailable, LEVEL app shows NO SENSOR");
    clock_rtc_start(BSP_I2C_SENS_PORT);   /* same bus, driver installed by imu_start */
    xTaskCreatePinnedToCore(power_task, "power", 3072, NULL, 3, NULL, 0);

    bsp_lvgl_loop();
}
