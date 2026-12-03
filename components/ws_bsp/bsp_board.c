#include "bsp_board.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "bsp";

/* ---------------------------------------------------------------- power */

static void power_init(void)
{
    /* Same sequence as the vendor demo: if the key is held at boot we were
     * switched on from battery, so latch the supply before it is released. */
    gpio_reset_pin(BSP_PIN_PWR_KEY);
    gpio_set_direction(BSP_PIN_PWR_KEY, GPIO_MODE_INPUT);
    gpio_reset_pin(BSP_PIN_PWR_LATCH);
    gpio_set_direction(BSP_PIN_PWR_LATCH, GPIO_MODE_OUTPUT);
    gpio_set_level(BSP_PIN_PWR_LATCH, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    if (!gpio_get_level(BSP_PIN_PWR_KEY)) {
        gpio_set_level(BSP_PIN_PWR_LATCH, 1);
        ESP_LOGI(TAG, "battery power-on, latch set");
    }
}

bool bsp_power_key_pressed(void)
{
    return gpio_get_level(BSP_PIN_PWR_KEY) == 0;
}

void bsp_power_off(void)
{
    ESP_LOGW(TAG, "power off");
    bsp_backlight_set(0);
    gpio_set_level(BSP_PIN_PWR_LATCH, 0);
}

/* ------------------------------------------------------------ backlight */

#define BL_TIMER   LEDC_TIMER_0
#define BL_CHANNEL LEDC_CHANNEL_0
#define BL_RES     LEDC_TIMER_13_BIT
#define BL_MAX     ((1 << 13) - 1)

static void backlight_init(void)
{
    ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = BL_RES,
        .timer_num = BL_TIMER,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&t));
    ledc_channel_config_t c = {
        .gpio_num = BSP_PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = BL_CHANNEL,
        .timer_sel = BL_TIMER,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&c));
}

void bsp_backlight_set(uint8_t percent)
{
    if (percent > 100) percent = 100;
    /* Perceptual curve: square law, with a floor so 1 % is still visible. */
    uint32_t duty = percent == 0 ? 0 : (uint32_t)BL_MAX * percent * percent / 10000;
    if (percent && duty < 60) duty = 60;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_CHANNEL, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_CHANNEL);
}

/* -------------------------------------------------------------- battery */

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
#define BAT_CH ADC_CHANNEL_7 /* GPIO8 */

static void battery_init(void)
{
    adc_oneshot_unit_init_cfg_t u = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_new_unit(&u, &s_adc) != ESP_OK) {
        s_adc = NULL;
        return;
    }
    adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_oneshot_config_channel(s_adc, BAT_CH, &ch);
    adc_cali_curve_fitting_config_t cc = {
        .unit_id = ADC_UNIT_1, .chan = BAT_CH, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cc, &s_cali) != ESP_OK) {
        s_cali = NULL;
        ESP_LOGW(TAG, "ADC calibration unavailable, battery reading is approximate");
    }
}

int bsp_battery_mv(void)
{
    if (!s_adc) return -1;
    int acc = 0;
    for (int i = 0; i < 8; i++) {
        int raw = 0, mv = 0;
        if (adc_oneshot_read(s_adc, BAT_CH, &raw) != ESP_OK) return -1;
        if (s_cali) adc_cali_raw_to_voltage(s_cali, raw, &mv);
        else mv = raw * 3300 / 4095;
        acc += mv;
    }
    /* 200k / 100k divider, vendor calibration factor 0.9945 */
    return (int)((acc / 8) * 3 / 0.9945f);
}

/* ----------------------------------------------------------------- init */

esp_err_t bsp_board_init(void)
{
    power_init();
    backlight_init();
    bsp_backlight_set(0); /* stays dark until the first frame is drawn */
    battery_init();
    return ESP_OK;
}
