/*
 * LCD + touch + LVGL 8.3 port. Mirrors the vendor demo's init sequence
 * (ST7789T with Waveshare register set, mirror X, BGR, little-endian RAM),
 * with double DMA line buffers and a recursive mutex around LVGL.
 */
#include "bsp_board.h"

#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "Vernon_ST7789T/Vernon_ST7789T.h"
#include "esp_lcd_touch.h"
#include "CST328.h"
#include "CST3530.h"

static const char *TAG = "bsp_disp";

#define LVGL_TICK_MS   2
#define BUF_LINES      40

static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_indev_drv_t s_indev_drv;
static esp_lcd_panel_handle_t s_panel;
static esp_lcd_touch_handle_t s_tp;
static SemaphoreHandle_t s_lvgl_mux;
static bsp_touch_hook_t s_touch_hook;

static bool on_color_trans_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    lv_disp_flush_ready((lv_disp_drv_t *)ctx);
    return false;
}

static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *map)
{
    esp_lcd_panel_draw_bitmap(s_panel, a->x1, a->y1, a->x2 + 1, a->y2 + 1, map);
}

static void touch_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    static int16_t last_x, last_y;   /* release reports the last pressed point */
    uint16_t x[1], y[1];
    uint8_t cnt = 0;
    bool pressed = false;

    if (s_tp) {
        esp_lcd_touch_read_data(s_tp);
        pressed = esp_lcd_touch_get_coordinates(s_tp, x, y, NULL, &cnt, 1) && cnt > 0;
    }
    if (pressed) {
        last_x = x[0] < BSP_LCD_H_RES ? x[0] : BSP_LCD_H_RES - 1;
        last_y = y[0] < BSP_LCD_V_RES ? y[0] : BSP_LCD_V_RES - 1;
    }
    data->point.x = last_x;
    data->point.y = last_y;
    data->state = pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
    if (s_touch_hook) s_touch_hook(pressed, data->point.x, data->point.y);
}

static void tick_cb(void *arg)
{
    lv_tick_inc(LVGL_TICK_MS);
}

static void lcd_init(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = BSP_PIN_LCD_SCLK,
        .mosi_io_num = BSP_PIN_LCD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BSP_LCD_H_RES * BUF_LINES * sizeof(uint16_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(BSP_LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = BSP_PIN_LCD_DC,
        .cs_gpio_num = BSP_PIN_LCD_CS,
        .pclk_hz = BSP_LCD_PCLK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_color_trans_done,
        .user_ctx = &s_disp_drv,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_HOST, &io_cfg, &io));

    esp_lcd_panel_dev_st7789t_config_t pcfg = {
        .reset_gpio_num = BSP_PIN_LCD_RST,
        .rgb_endian = LCD_RGB_ENDIAN_BGR,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789t(io, &pcfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));
}

static void touch_init(void)
{
    /* V1 boards: CST328. V2 boards may carry CST3530 instead. TOUCH_Init()
     * installs the I2C1 driver that TOUCH2_Init() then reuses. */
    if (TOUCH_Init(&s_tp) == ESP_OK) {
        ESP_LOGI(TAG, "touch: CST328");
        return;
    }
    ESP_LOGW(TAG, "CST328 not found, trying CST3530");
    if (TOUCH2_Init(&s_tp) == ESP_OK) {
        ESP_LOGI(TAG, "touch: CST3530");
        return;
    }
    s_tp = NULL;
    ESP_LOGE(TAG, "no touch controller found, UI will be view-only");
}

static void *alloc_buf(size_t bytes)
{
    void *p = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    assert(p);
    return p;
}

lv_disp_t *bsp_display_start(void)
{
    s_lvgl_mux = xSemaphoreCreateRecursiveMutex();
    lv_init();
    lcd_init();
    touch_init();

    const size_t px = BSP_LCD_H_RES * BUF_LINES;
    lv_disp_draw_buf_init(&s_draw_buf, alloc_buf(px * sizeof(lv_color_t)), alloc_buf(px * sizeof(lv_color_t)), px);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = BSP_LCD_H_RES;
    s_disp_drv.ver_res = BSP_LCD_V_RES;
    s_disp_drv.flush_cb = flush_cb;
    s_disp_drv.draw_buf = &s_draw_buf;
    lv_disp_t *disp = lv_disp_drv_register(&s_disp_drv);

    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type = LV_INDEV_TYPE_POINTER;
    s_indev_drv.disp = disp;
    s_indev_drv.read_cb = touch_read_cb;
    lv_indev_drv_register(&s_indev_drv);

    const esp_timer_create_args_t targs = {.callback = tick_cb, .name = "lv_tick"};
    esp_timer_handle_t t;
    ESP_ERROR_CHECK(esp_timer_create(&targs, &t));
    ESP_ERROR_CHECK(esp_timer_start_periodic(t, LVGL_TICK_MS * 1000));
    return disp;
}

void bsp_touch_set_hook(bsp_touch_hook_t hook)
{
    s_touch_hook = hook;
}

bool bsp_lvgl_lock(uint32_t timeout_ms)
{
    TickType_t t = timeout_ms == 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lvgl_mux, t) == pdTRUE;
}

void bsp_lvgl_unlock(void)
{
    xSemaphoreGiveRecursive(s_lvgl_mux);
}

void bsp_lvgl_loop(void)
{
    for (;;) {
        uint32_t wait = 5;
        if (bsp_lvgl_lock(0)) {
            wait = lv_timer_handler();
            bsp_lvgl_unlock();
        }
        if (wait < 2) wait = 2;
        if (wait > 20) wait = 20;
        vTaskDelay(pdMS_TO_TICKS(wait));
    }
}
