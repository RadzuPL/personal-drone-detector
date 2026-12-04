/* NEO-6M on a UART: line assembler + 1 Hz PUBX,00 poll for accuracy. */
#ifdef ESP_PLATFORM
#include <string.h>
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gnss.h"

static const char *TAG = "gnss";
static int s_uart;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void gnss_task(void *arg)
{
    static const char poll[] = "$PUBX,00*33\r\n";
    char line[128];
    size_t len = 0;
    uint8_t rx[64];
    uint32_t last_poll = 0;
    bool reported = false;

    for (;;) {
        int n = uart_read_bytes(s_uart, rx, sizeof rx, pdMS_TO_TICKS(50));
        for (int i = 0; i < n; i++) {
            char c = (char)rx[i];
            if (c == '$') len = 0;                    /* resync on every start */
            if (c == '\n') {
                line[len] = 0;
                if (len) gnss_feed_line(line);
                len = 0;
            } else if (len < sizeof line - 1) {
                line[len++] = c;
            }
        }
        uint32_t t = now_ms();
        if (t - last_poll >= 1000) {
            last_poll = t;
            uart_write_bytes(s_uart, poll, sizeof poll - 1);
            if (!reported) {
                gnss_data_t d;
                gnss_get(&d);
                if (d.link) {
                    ESP_LOGI(TAG, "NMEA link up");
                    reported = true;
                }
            }
        }
    }
}

void gnss_uart_start(int uart_num, int tx_pin, int rx_pin, int baud)
{
    s_uart = uart_num;
    gnss_set_clock(now_ms);
    uart_config_t cfg = {
        .baud_rate = baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(uart_num, 2048, 256, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(uart_num, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(uart_num, tx_pin, rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    xTaskCreatePinnedToCore(gnss_task, "gnss", 4096, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "UART%d %d baud, TX=%d RX=%d", uart_num, baud, tx_pin, rx_pin);
}
#endif
