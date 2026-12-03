/*
 * Compatibility shim (personal-drone-detector).
 * The vendored Waveshare touch drivers include "ST7789.h" only to get the
 * panel resolution macros and the shared I2C pin definitions from CST328.h.
 */
#pragma once
#define EXAMPLE_LCD_H_RES 240
#define EXAMPLE_LCD_V_RES 320
#include "esp_lcd_touch/esp_lcd_touch.h"
#include "CST328.h"
