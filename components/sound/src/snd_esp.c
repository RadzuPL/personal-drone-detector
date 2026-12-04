/*
 * I2S output to the on-board DAC. Untested on hardware so far.
 * A small task owns the channel: it is enabled only while a sound plays,
 * so the DAC sits idle (no hiss, less current) the rest of the time.
 */
#include "snd.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "snd";
static i2s_chan_handle_t s_tx;
static QueueHandle_t s_q;
static volatile uint8_t s_vol = 60;

#define CHUNK 256

static void snd_task(void *arg)
{
    static int16_t buf[CHUNK];
    snd_voice_t v;
    snd_id_t id;
    for (;;) {
        if (xQueueReceive(s_q, &id, portMAX_DELAY) != pdTRUE) continue;
        if (!s_vol) continue;
        snd_voice_start(&v, id, s_vol);
        i2s_channel_enable(s_tx);
        for (;;) {
            snd_id_t nid;
            if (xQueueReceive(s_q, &nid, 0) == pdTRUE) snd_voice_start(&v, nid, s_vol);   /* newest wins */
            size_t n = snd_voice_fill(&v, buf, CHUNK);
            if (!n) break;
            size_t w;
            i2s_channel_write(s_tx, buf, n * sizeof buf[0], &w, portMAX_DELAY);
        }
        for (int i = 0; i < CHUNK; i++) buf[i] = 0;   /* flush DMA with silence */
        for (int i = 0; i < 4; i++) { size_t w; i2s_channel_write(s_tx, buf, sizeof buf, &w, portMAX_DELAY); }
        i2s_channel_disable(s_tx);   /* a queued sound re-enables it right away */
    }
}

bool snd_start(int bck, int ws, int dout)
{
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.auto_clear = true;
    if (i2s_new_channel(&cc, &s_tx, NULL) != ESP_OK) { ESP_LOGE(TAG, "no I2S channel"); return false; }
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SND_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = bck, .ws = ws, .dout = dout, .din = I2S_GPIO_UNUSED },
    };
    if (i2s_channel_init_std_mode(s_tx, &sc) != ESP_OK) { ESP_LOGE(TAG, "I2S init failed"); return false; }
    s_q = xQueueCreate(4, sizeof(snd_id_t));
    xTaskCreate(snd_task, "snd", 3072, NULL, 4, NULL);
    ESP_LOGI(TAG, "I2S out on BCK %d WS %d DOUT %d", bck, ws, dout);
    return true;
}

void snd_play(snd_id_t id)
{
    if (s_q && s_vol) xQueueSend(s_q, &id, 0);
}

void snd_set_volume(uint8_t p) { s_vol = p > 100 ? 100 : p; }
