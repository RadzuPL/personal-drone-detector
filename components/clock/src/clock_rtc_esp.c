/* PCF85063 (I2C 0x51) on the sensor bus. Untested on hardware. */
#include "driver/i2c.h"
#include "esp_log.h"
#include "clock.h"

#define ADDR 0x51
#define REG_SEC 0x04
static int s_port = -1;
static const char *TAG = "rtc";

static uint8_t bcd2(uint8_t v) { return (uint8_t)((v >> 4) * 10 + (v & 0x0F)); }
static uint8_t tobcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

bool clock_rtc_write(int64_t epoch)
{
    if (s_port < 0) return false;
    clock_tm_t t;
    clock_tm_from(epoch, &t);
    uint8_t b[8] = { REG_SEC, tobcd(t.ss), tobcd(t.mm), tobcd(t.hh), tobcd(t.day), t.wday, tobcd(t.mon), tobcd(t.year % 100) };
    bool ok = i2c_master_write_to_device(s_port, ADDR, b, sizeof b, pdMS_TO_TICKS(20)) == ESP_OK;
    if (ok) ESP_LOGI(TAG, "set from GNSS %04u-%02u-%02u %02u:%02u:%02u UTC", t.year, t.mon, t.day, t.hh, t.mm, t.ss);
    return ok;
}

bool clock_rtc_start(int port)
{
    s_port = port;
    uint8_t reg = REG_SEC, b[7];
    if (i2c_master_write_read_device(port, ADDR, &reg, 1, b, 7, pdMS_TO_TICKS(20)) != ESP_OK) {
        ESP_LOGW(TAG, "PCF85063 not answering");
        s_port = -1;
        return false;
    }
    if (b[0] & 0x80) { ESP_LOGW(TAG, "oscillator was stopped, time invalid until GNSS fix"); return true; }
    uint16_t y = 2000 + bcd2(b[6]);
    uint8_t mon = bcd2(b[5] & 0x1F), d = bcd2(b[3] & 0x3F);
    if (y < 2024 || mon < 1 || mon > 12 || d < 1 || d > 31) { ESP_LOGW(TAG, "implausible RTC date"); return true; }
    clock_set_utc(clock_epoch_from(y, mon, d, bcd2(b[2] & 0x3F), bcd2(b[1] & 0x7F), bcd2(b[0] & 0x7F)), CLOCK_RTC);
    return true;
}
