/*
 * Radio front-end for the Remote ID receiver (ESP32-S3):
 *  - Wi-Fi in promiscuous mode, management frames only, hopping 1/6/11
 *    with most of the time on 6 (NAN discovery channel, most beacons).
 *  - NimBLE passive scan; with extended advertising enabled it scans both
 *    1M (BT4 legacy + BT5 extended) and Coded PHY (BT5 long range).
 *
 * While the hotspot runs or the Wi-Fi client is associated, hopping pauses,
 * the receiver listens on that channel only (the hotspot uses 6, the NAN
 * channel) and BLE scans with half the duty so Wi-Fi handshakes get air time.
 * A guard puts the hotspot back on its channel if a hop ever raced the switch.
 */
#include <string.h>
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "rid.h"

static const char *TAG = "rid";

static volatile bool s_on;
static bool s_wifi_ok, s_ble_ok, s_ble_synced, s_ble_scanning;
static TaskHandle_t s_hop_task;

/* ------------------------------------------------------------------ Wi-Fi */

static void promisc_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    if (type != WIFI_PKT_MGMT || !s_on) return;
    const wifi_promiscuous_pkt_t *p = buf;
    int len = p->rx_ctrl.sig_len - 4;   /* strip FCS */
    if (len <= 0) return;
    rid_parse_wifi(p->payload, len, (int8_t)p->rx_ctrl.rssi);
}

static bool channel_pinned(void)
{
    wifi_mode_t m;
    if (esp_wifi_get_mode(&m) != ESP_OK) return true;   /* unknown: hands off */
    if (m != WIFI_MODE_STA) return true;                /* AP / APSTA / NULL  */
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK;   /* associated */
}

/* The hotspot must stay on its configured channel. A hop that raced with the
 * switch to AP mode (checked STA, then the mode changed before set_channel)
 * would move the radio away from the channel the beacons advertise, and
 * clients then fail to join. Put it back if that ever happened. */
static void ap_channel_guard(void)
{
    wifi_mode_t m;
    if (esp_wifi_get_mode(&m) != ESP_OK || (m != WIFI_MODE_AP && m != WIFI_MODE_APSTA)) return;
    wifi_config_t c;
    uint8_t ch; wifi_second_chan_t sc;
    if (esp_wifi_get_config(WIFI_IF_AP, &c) != ESP_OK || !c.ap.channel) return;
    if (esp_wifi_get_channel(&ch, &sc) == ESP_OK && ch != c.ap.channel) {
        ESP_LOGW(TAG, "hotspot radio on ch %u, back to %u", ch, c.ap.channel);
        esp_wifi_set_channel(c.ap.channel, WIFI_SECOND_CHAN_NONE);
    }
}

static void ble_scan(bool on);
static volatile bool s_ble_low;   /* lighter BLE duty while a Wi-Fi link is up */

static void hop_task(void *arg)
{
    static const struct { uint8_t ch; uint16_t ms; } plan[] = { { 6, 600 }, { 1, 150 }, { 6, 600 }, { 11, 150 } };
    int i = 0;
    for (;;) {
        bool pinned = s_wifi_ok && channel_pinned();
        if (s_wifi_ok) ap_channel_guard();   /* also with the receiver off */
        if (s_on && pinned != s_ble_low) {   /* coexistence: give Wi-Fi more air time */
            s_ble_low = pinned;
            ble_scan(false);
            ble_scan(true);
        }
        if (s_on && pinned) {
            /* hotspot or client link up: stay on its channel */
            uint8_t ch; wifi_second_chan_t sc;
            if (esp_wifi_get_channel(&ch, &sc) == ESP_OK) rid_set_channel(ch);
            vTaskDelay(pdMS_TO_TICKS(500));
        } else if (s_on && s_wifi_ok) {
            if (channel_pinned()) continue;   /* mode changed meanwhile: never hop an AP */
            esp_wifi_set_channel(plan[i].ch, WIFI_SECOND_CHAN_NONE);
            rid_set_channel(plan[i].ch);
            vTaskDelay(pdMS_TO_TICKS(plan[i].ms));
            i = (i + 1) % (int)(sizeof(plan) / sizeof(plan[0]));
        } else {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

static void wifi_init(void)
{
    esp_err_t e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) { ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(e)); return; }

    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_ERR_WIFI_NOT_INIT) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        if ((e = esp_wifi_init(&cfg)) != ESP_OK) { ESP_LOGE(TAG, "wifi init: %s", esp_err_to_name(e)); return; }
        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        esp_wifi_set_mode(WIFI_MODE_STA);
        if ((e = esp_wifi_start()) != ESP_OK) { ESP_LOGE(TAG, "wifi start: %s", esp_err_to_name(e)); return; }
    }
    wifi_promiscuous_filter_t f = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT };
    esp_wifi_set_promiscuous_filter(&f);
    esp_wifi_set_promiscuous_rx_cb(promisc_cb);
    s_wifi_ok = true;
    xTaskCreate(hop_task, "rid_hop", 2560, NULL, 4, &s_hop_task);
}

/* -------------------------------------------------------------------- BLE */

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    switch (ev->type) {
#if MYNEWT_VAL(BLE_EXT_ADV)
    case BLE_GAP_EVENT_EXT_DISC: {
        const struct ble_gap_ext_disc_desc *d = &ev->ext_disc;
        if (d->data_status != BLE_GAP_EXT_ADV_DATA_STATUS_COMPLETE) return 0;
        uint8_t mac[6];
        for (int i = 0; i < 6; i++) mac[i] = d->addr.val[5 - i];   /* NimBLE stores LSB first */
        bool legacy = d->props & 0x10;                             /* HCI: legacy PDU bit */
        rid_parse_ble_adv(mac, d->data, d->length_data, d->rssi, !legacy);
        return 0;
    }
#else
    case BLE_GAP_EVENT_DISC: {
        uint8_t mac[6];
        for (int i = 0; i < 6; i++) mac[i] = ev->disc.addr.val[5 - i];
        rid_parse_ble_adv(mac, ev->disc.data, ev->disc.length_data, ev->disc.rssi, false);
        return 0;
    }
#endif
    case BLE_GAP_EVENT_DISC_COMPLETE:
        s_ble_scanning = false;
        return 0;
    default:
        return 0;
    }
}

static void ble_scan(bool on)
{
    if (!s_ble_ok) return;
    if (!s_ble_synced) return;
    if (!on) {
        if (s_ble_scanning) ble_gap_disc_cancel();
        s_ble_scanning = false;
        return;
    }
    if (s_ble_scanning) return;
    uint8_t own;
    if (ble_hs_id_infer_auto(0, &own) != 0) return;
    int rc;
#if MYNEWT_VAL(BLE_EXT_ADV)
    /* 100 ms interval; per PHY 30 ms window (60 % air time for both), or
     * 15 ms (30 %) while a hotspot / client link needs the radio */
    uint16_t win = s_ble_low ? 24 : 48;
    struct ble_gap_ext_disc_params p1m = { .itvl = 160, .window = win, .passive = 1 };
    struct ble_gap_ext_disc_params coded = { .itvl = 160, .window = win, .passive = 1 };
    rc = ble_gap_ext_disc(own, 0, 0, 0, 0, 0, &p1m, &coded, gap_event, NULL);
    if (rc != 0)   /* controller refused Coded PHY scan: 1M only */
        rc = ble_gap_ext_disc(own, 0, 0, 0, 0, 0, &p1m, NULL, gap_event, NULL);
#else
    struct ble_gap_disc_params p = { .itvl = 160, .window = s_ble_low ? 32 : 80, .passive = 1, .filter_duplicates = 0 };
    rc = ble_gap_disc(own, BLE_HS_FOREVER, &p, gap_event, NULL);
#endif
    if (rc == 0) s_ble_scanning = true;
    else ESP_LOGW(TAG, "BLE scan start rc=%d", rc);
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    s_ble_synced = true;
    ble_scan(s_on);
}

static void on_reset(int reason)
{
    s_ble_synced = s_ble_scanning = false;
    ESP_LOGW(TAG, "NimBLE reset %d", reason);
}

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void ble_init(void)
{
    esp_err_t e = nimble_port_init();
    if (e != ESP_OK) { ESP_LOGE(TAG, "nimble init: %s", esp_err_to_name(e)); return; }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    nimble_port_freertos_init(host_task);
    s_ble_ok = true;
}

/* ------------------------------------------------------------------ public */

void rid_radio_enable(bool on)
{
    static bool inited;
    if (on && !inited) {
        inited = true;
        wifi_init();
        ble_init();
    }
    if (!inited) return;
    s_on = on;
    if (s_wifi_ok) esp_wifi_set_promiscuous(on);
    if (s_ble_ok) ble_scan(on);   /* called again from on_sync if not synced yet */
    ESP_LOGI(TAG, "receiver %s (wifi %d, ble %d)", on ? "on" : "off", s_wifi_ok, s_ble_ok);
}
