/*
 * Wi-Fi client / hotspot. Untested on hardware so far.
 *
 * NVS namespace "net": sta_ssid, sta_pass, ap_pass. The hotspot password is
 * generated on first use and shown on the device (SETUP > RADIO, with a join QR).
 * The hotspot runs on channel 6, the Wi-Fi NAN channel of Remote ID, so the
 * drone receiver keeps hearing NAN while the AP is up.
 */
#include <stdio.h>
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "net.h"
#include "net_priv.h"
#include "nvs.h"

static const char *TAG = "net";

#define AP_CHANNEL 6
#define AP_MAX_CONN 4
#define RETRY_MS 5000

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t s_lock;
static net_info_t s_info;
static esp_netif_t *s_sta, *s_ap;
static esp_timer_handle_t s_retry;
static bool s_ok, s_cfg_dirty;
const char *net_fw_version = "?";

/* ----------------------------------------------------------------- NVS */

bool net_nvs_get_str(const char *key, char *out, size_t n)
{
    nvs_handle_t h;
    out[0] = 0;
    if (nvs_open("net", NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = n;
    esp_err_t e = nvs_get_str(h, key, out, &len);
    nvs_close(h);
    if (e != ESP_OK) out[0] = 0;
    return e == ESP_OK;
}

void net_nvs_set_str(const char *key, const char *v)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, key, v);
    nvs_commit(h);
    nvs_close(h);
}

static void ap_password(char *out, size_t n)
{
    if (net_nvs_get_str("ap_pass", out, n) && strlen(out) >= 8) return;
    static const char al[] = "abcdefghjkmnpqrstuvwxyz23456789";   /* no 0/O, 1/l/i */
    for (int i = 0; i < 10; i++) out[i] = al[esp_random() % (sizeof(al) - 1)];
    out[10] = 0;
    net_nvs_set_str("ap_pass", out);
}

/* -------------------------------------------------------------- events */

static void set_conn(bool c, const char *ip)
{
    taskENTER_CRITICAL(&s_mux);
    s_info.connected = c;
    snprintf(s_info.ip, sizeof s_info.ip, "%s", ip ? ip : "");
    taskEXIT_CRITICAL(&s_mux);
}

static void retry_cb(void *arg)
{
    if (s_info.mode == NETM_STA && !s_info.connected) esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_DISCONNECTED:
            set_conn(false, NULL);
            net_web_stop_if(NETM_STA);
            if (s_info.mode == NETM_STA) esp_timer_start_once(s_retry, RETRY_MS * 1000ULL);
            break;
        case WIFI_EVENT_AP_START:
            set_conn(true, "192.168.4.1");
            net_web_start();
            break;
        case WIFI_EVENT_AP_STOP:
            set_conn(false, NULL);
            break;
        case WIFI_EVENT_AP_STACONNECTED:
            taskENTER_CRITICAL(&s_mux); s_info.clients++; taskEXIT_CRITICAL(&s_mux);
            break;
        case WIFI_EVENT_AP_STADISCONNECTED:
            taskENTER_CRITICAL(&s_mux); if (s_info.clients) s_info.clients--; taskEXIT_CRITICAL(&s_mux);
            break;
        default:
            break;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        char ip[16];
        snprintf(ip, sizeof ip, IPSTR, IP2STR(&e->ip_info.ip));
        ESP_LOGI(TAG, "connected, ip %s", ip);
        set_conn(true, ip);
        net_web_start();
    }
}

/* -------------------------------------------------------------- public */

void net_init(const char *fw_version)
{
    net_fw_version = fw_version ? fw_version : "?";
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) { ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(e)); return; }
    s_sta = esp_netif_create_default_wifi_sta();
    s_ap = esp_netif_create_default_wifi_ap();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    if ((e = esp_wifi_init(&cfg)) != ESP_OK) { ESP_LOGE(TAG, "wifi init: %s", esp_err_to_name(e)); return; }
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    const esp_timer_create_args_t ta = { .callback = retry_cb, .name = "net_retry" };
    esp_timer_create(&ta, &s_retry);
    if ((e = esp_wifi_start()) != ESP_OK) { ESP_LOGE(TAG, "wifi start: %s", esp_err_to_name(e)); return; }
    s_ok = true;
}

void net_set_mode(net_mode_e m)
{
    if (!s_ok) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_timer_stop(s_retry);
    net_web_stop();
    if (s_info.mode == NETM_STA) esp_wifi_disconnect();
    taskENTER_CRITICAL(&s_mux);
    s_info.mode = m;
    s_info.connected = false;
    s_info.clients = 0;
    s_info.ip[0] = s_info.ssid[0] = s_info.pass[0] = 0;
    taskEXIT_CRITICAL(&s_mux);

    if (m == NETM_AP) {
        uint8_t mac[6];
        esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
        wifi_config_t c = { 0 };
        int n = snprintf((char *)c.ap.ssid, sizeof c.ap.ssid, "CPL-DD1-%02X%02X", mac[4], mac[5]);
        c.ap.ssid_len = (uint8_t)n;
        ap_password((char *)c.ap.password, sizeof c.ap.password);
        c.ap.channel = AP_CHANNEL;
        c.ap.max_connection = AP_MAX_CONN;
        c.ap.authmode = WIFI_AUTH_WPA2_PSK;
        c.ap.pmf_cfg.required = false;
        esp_err_t e1 = esp_wifi_set_mode(WIFI_MODE_AP);
        esp_err_t e2 = esp_wifi_set_config(WIFI_IF_AP, &c);
        if (e1 != ESP_OK || e2 != ESP_OK)
            ESP_LOGE(TAG, "hotspot setup: mode %s, config %s", esp_err_to_name(e1), esp_err_to_name(e2));
        /* show what the driver really runs with, not what we meant to give it */
        wifi_config_t run = { 0 };
        if (esp_wifi_get_config(WIFI_IF_AP, &run) == ESP_OK && run.ap.ssid[0]) c = run;
        taskENTER_CRITICAL(&s_mux);
        snprintf(s_info.ssid, sizeof s_info.ssid, "%.*s", (int)sizeof c.ap.ssid, (char *)c.ap.ssid);
        size_t pl = strnlen((char *)c.ap.password, sizeof c.ap.password);   /* web allows 8-20 */
        if (pl >= sizeof s_info.pass) pl = sizeof s_info.pass - 1;
        memcpy(s_info.pass, c.ap.password, pl);
        s_info.pass[pl] = 0;
        taskEXIT_CRITICAL(&s_mux);
        ESP_LOGI(TAG, "hotspot %s, ch %u, auth %d, pass %u chars", s_info.ssid, c.ap.channel, c.ap.authmode,
                 (unsigned)strlen(s_info.pass));
    } else {
        esp_wifi_set_mode(WIFI_MODE_STA);
        if (m == NETM_STA) {
            wifi_config_t c = { 0 };
            net_nvs_get_str("sta_ssid", (char *)c.sta.ssid, sizeof c.sta.ssid);
            net_nvs_get_str("sta_pass", (char *)c.sta.password, sizeof c.sta.password);
            taskENTER_CRITICAL(&s_mux);
            snprintf(s_info.ssid, sizeof s_info.ssid, "%s", (char *)c.sta.ssid);
            taskEXIT_CRITICAL(&s_mux);
            if (c.sta.ssid[0]) {
                c.sta.threshold.authmode = c.sta.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
                esp_wifi_set_config(WIFI_IF_STA, &c);
                esp_wifi_connect();
                ESP_LOGI(TAG, "joining %s", s_info.ssid);
            } else {
                ESP_LOGW(TAG, "client mode without a network: set it in the hotspot web page");
            }
        }
    }
    xSemaphoreGive(s_lock);
}

void net_get_info(net_info_t *out)
{
    taskENTER_CRITICAL(&s_mux);
    *out = s_info;
    taskEXIT_CRITICAL(&s_mux);
    if (out->mode == NETM_STA && out->connected) {
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) out->rssi = ap.rssi;
    }
}

void net_mark_cfg_dirty(void) { s_cfg_dirty = true; }

static net_mode_e s_req_mode;
static esp_timer_handle_t s_req;
static void req_cb(void *arg) { net_set_mode(s_req_mode); }

void net_request_mode(net_mode_e m)
{
    if (!s_ok) return;
    s_req_mode = m;
    if (!s_req) {
        const esp_timer_create_args_t ta = { .callback = req_cb, .name = "net_req" };
        if (esp_timer_create(&ta, &s_req) != ESP_OK) return;
    }
    esp_timer_stop(s_req);
    esp_timer_start_once(s_req, 300 * 1000);   /* after the HTTP reply went out */
}

void net_web_stop_if(net_mode_e only)
{
    if (s_info.mode == only) net_web_stop();
}

bool net_take_cfg_dirty(void)
{
    bool d = s_cfg_dirty;
    s_cfg_dirty = false;
    return d;
}
