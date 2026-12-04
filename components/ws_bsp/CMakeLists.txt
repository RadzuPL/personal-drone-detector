idf_component_register(
    SRCS
        "bsp_board.c"
        "bsp_display.c"
        "vendor/Vernon_ST7789T/Vernon_ST7789T.c"
        "vendor/esp_lcd_touch/esp_lcd_touch.c"
        "vendor/touch/CST328.c"
        "vendor/touch/CST3530.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "vendor" "vendor/esp_lcd_touch" "vendor/touch"
    REQUIRES lvgl driver esp_lcd esp_adc
    PRIV_REQUIRES esp_timer
)
# Vendor code: keep it building as-is, do not let its warnings fail our build.
set_source_files_properties(
    "vendor/Vernon_ST7789T/Vernon_ST7789T.c"
    "vendor/esp_lcd_touch/esp_lcd_touch.c"
    "vendor/touch/CST328.c"
    "vendor/touch/CST3530.c"
    PROPERTIES COMPILE_OPTIONS "-Wno-error;-w")
