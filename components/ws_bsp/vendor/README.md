# Vendored Waveshare drivers

Copied unchanged from the manufacturer's demo package
`ESP32-S3-Touch-LCD-2.8-V2-Demo.zip` → `ESP-IDF/ESP32-S3-Touch-LCD-2.8-Test/main`:

| Folder | Origin | Licence |
|---|---|---|
| `Vernon_ST7789T/` | `LCD_Driver/Vernon_ST7789T` (Espressif ST7789 driver + Waveshare init sequence) | Apache-2.0 (Espressif header) |
| `esp_lcd_touch/` | `Touch_Driver/esp_lcd_touch` (Espressif esp_lcd_touch) | Apache-2.0 |
| `touch/CST328.*`, `touch/CST3530.*` | `Touch_Driver/` (Waveshare) | no licence stated by vendor |

Only addition: `touch/ST7789.h` — a shim replacing the demo's `ST7789.h`
so the touch drivers build without the rest of the demo.

Do not edit these files; wrap them in `../bsp_*.c` instead. That keeps
diffs against a future vendor update trivial.
