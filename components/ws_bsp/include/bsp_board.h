/*
 * Board support for Waveshare ESP32-S3-Touch-LCD-2.8 (V1 / V2).
 * Pin map verified against the vendor schematic and demo package.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Display: ST7789T, 240x320, SPI3 ---------------------------------- */
#define BSP_LCD_H_RES        240
#define BSP_LCD_V_RES        320
#define BSP_LCD_SPI_HOST     SPI3_HOST
#define BSP_LCD_PCLK_HZ      (80 * 1000 * 1000)
#define BSP_PIN_LCD_MOSI     45
#define BSP_PIN_LCD_SCLK     40
#define BSP_PIN_LCD_CS       42
#define BSP_PIN_LCD_DC       41
#define BSP_PIN_LCD_RST      39
#define BSP_PIN_LCD_BL       5

/* ---- Touch: CST328 (0x1A) or CST3530 (0x58) on I2C1 -------------------- */
#define BSP_PIN_TP_SDA       1
#define BSP_PIN_TP_SCL       3
#define BSP_PIN_TP_RST       2
#define BSP_PIN_TP_INT       4

/* ---- Sensor bus I2C0: QMI8658 IMU, PCF85063 RTC ------------------------ */
#define BSP_I2C_SENS_PORT    0
#define BSP_PIN_I2C_SDA      11
#define BSP_PIN_I2C_SCL      10
#define BSP_PIN_IMU_INT1     13
#define BSP_PIN_IMU_INT2     12
#define BSP_PIN_RTC_INT      9

/* ---- Power ---------------------------------------------------------- */
#define BSP_PIN_PWR_KEY      6   /* input, low = pressed                    */
#define BSP_PIN_PWR_LATCH    7   /* drive high to keep running on battery   */
#define BSP_PIN_BAT_ADC      8   /* ADC1_CH7, divider 200k/100k -> x3       */

/* ---- GNSS (u-blox NEO-6M) on connector J6 (SH1.0 4P: RXD TXD 3V3 GND) -- */
#define BSP_GNSS_UART        1
#define BSP_PIN_GNSS_RX      44  /* board RXD  <- GPS TX */
#define BSP_PIN_GNSS_TX      43  /* board TXD  -> GPS RX */

/* ---- Audio: I2S DAC (PCM5101) -> speaker header ------------------------ */
#define BSP_PIN_I2S_BCK      48
#define BSP_PIN_I2S_WS       38
#define BSP_PIN_I2S_DOUT     47

typedef void (*bsp_touch_hook_t)(bool pressed, int16_t x, int16_t y);

/** Power latch, battery ADC, backlight. Call first in app_main(). */
esp_err_t bsp_board_init(void);

/** LCD + touch + LVGL port. Returns the LVGL display. */
lv_disp_t *bsp_display_start(void);

/** Optional raw-touch observer (gesture engine). Called from LVGL context. */
void bsp_touch_set_hook(bsp_touch_hook_t hook);

/** Backlight 0..100 %. */
void bsp_backlight_set(uint8_t percent);

/** Battery voltage in mV, -1 if ADC not ready. */
int bsp_battery_mv(void);

/** Cut the power latch. Only switches off when running from battery. */
void bsp_power_off(void);

/** True while the power key is held (debounced by caller). */
bool bsp_power_key_pressed(void);

/** LVGL is not thread-safe: take this lock in any task other than the UI task. */
bool bsp_lvgl_lock(uint32_t timeout_ms);
void bsp_lvgl_unlock(void);

/** Run lv_timer_handler forever (call from app_main after building the UI). */
void bsp_lvgl_loop(void) __attribute__((noreturn));

#ifdef __cplusplus
}
#endif
