/*
 * Web config + OTA:
 *   GET  /             config page (web/index.html, embedded)
 *   GET  /api/status   JSON: firmware, network, device settings
 *   POST /api/config   urlencoded: theme, bright, demo, rid, sta_ssid, sta_pass, ap_pass
 *   POST /ota          raw application .bin (release: pdd-vX.Y.Z-ota.bin, not the usb-full image)
 * Device settings go to NVS namespace "ui" (same keys as the UI) and the UI
 * reloads them on its next tick (net_take_cfg_dirty).
 * No login: the page is reachable only on the hotspot (WPA2) or your own LAN.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "net_priv.h"
#include "nvs.h"

static const char *TAG = "web";
static httpd_handle_t s_srv;

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

/* ------------------------------------------------------------ helpers */

static uint8_t ui_u8(const char *key, uint8_t def)
{
    nvs_handle_t h;
    uint8_t v = def;
    if (nvs_open("ui", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, key, &v) != ESP_OK) v = def;
        nvs_close(h);
    }
    return v;
}

static void ui_set_u8(const char *key, uint8_t v)
{
    nvs_handle_t h;
    if (nvs_open("ui", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, key, v);
    nvs_commit(h);
    nvs_close(h);
}

static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char h[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(h, NULL, 16);
            s += 2;
        } else *o++ = *s;
    }
    *o = 0;
}

/* JSON string escape into out (quotes not included) */
static void jesc(char *out, size_t n, const char *in)
{
    size_t k = 0;
    for (; *in && k + 7 < n; in++) {
        unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') { out[k++] = '\\'; out[k++] = (char)c; }
        else if (c < 0x20) k += (size_t)snprintf(out + k, n - k, "\\u%04x", c);
        else out[k++] = (char)c;
    }
    out[k] = 0;
}

/* ----------------------------------------------------------- handlers */

static esp_err_t h_index(httpd_req_t *r)
{
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_send(r, index_html_start, index_html_end - index_html_start - 1);   /* EMBED_TXTFILES adds a NUL */
}

static esp_err_t h_status(httpd_req_t *r)
{
    net_info_t ni;
    net_get_info(&ni);
    char ssid[80], sta[80], tmp[40];
    jesc(ssid, sizeof ssid, ni.ssid);
    net_nvs_get_str("sta_ssid", tmp, sizeof tmp);
    jesc(sta, sizeof sta, tmp);
    const esp_partition_t *run = esp_ota_get_running_partition();
    char buf[512];
    snprintf(buf, sizeof buf,
             "{\"fw\":\"%s\",\"part\":\"%s\",\"mode\":%d,\"ip\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,"
             "\"sta_ssid\":\"%s\",\"theme\":%u,\"bright\":%u,\"demo\":%u,\"rid\":%u,"
             "\"uptime\":%lu,\"heap\":%lu}",
             net_fw_version, run ? run->label : "?", (int)ni.mode, ni.ip, ssid, ni.rssi, sta,
             ui_u8("theme", 0), ui_u8("bright", 70), ui_u8("demo", 1), ui_u8("rid", 1),
             (unsigned long)(esp_timer_get_time() / 1000000), (unsigned long)esp_get_free_heap_size());
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, buf);
}

static esp_err_t h_config(httpd_req_t *r)
{
    char body[512];
    if (r->content_len >= sizeof body) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "too long");
    int got = 0;
    while (got < (int)r->content_len) {
        int n = httpd_req_recv(r, body + got, r->content_len - got);
        if (n <= 0) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "read");
        got += n;
    }
    body[got] = 0;

    bool sta_changed = false, ui_changed = false;
    char *save = NULL;
    for (char *kv = strtok_r(body, "&", &save); kv; kv = strtok_r(NULL, "&", &save)) {
        char *eq = strchr(kv, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = kv, *v = eq + 1;
        url_decode(v);
        int iv = atoi(v);
        if (!strcmp(k, "theme") && iv >= 0 && iv < 16) { ui_set_u8("theme", (uint8_t)iv); ui_changed = true; }
        else if (!strcmp(k, "bright") && iv >= 5 && iv <= 100) { ui_set_u8("bright", (uint8_t)iv); ui_changed = true; }
        else if (!strcmp(k, "demo")) { ui_set_u8("demo", iv ? 1 : 0); ui_changed = true; }
        else if (!strcmp(k, "rid")) { ui_set_u8("rid", iv ? 1 : 0); ui_changed = true; }
        else if (!strcmp(k, "sta_ssid") && strlen(v) <= 32) { net_nvs_set_str("sta_ssid", v); sta_changed = true; }
        else if (!strcmp(k, "sta_pass") && strlen(v) <= 63) { net_nvs_set_str("sta_pass", v); sta_changed = true; }
        else if (!strcmp(k, "ap_pass") && strlen(v) >= 8 && strlen(v) <= 20) net_nvs_set_str("ap_pass", v);
    }
    if (ui_changed) net_mark_cfg_dirty();
    net_info_t ni;
    net_get_info(&ni);
    if (sta_changed && ni.mode == NETM_STA) net_request_mode(NETM_STA);
    httpd_resp_set_type(r, "application/json");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}

static void reboot_cb(void *arg) { esp_restart(); }

static esp_err_t h_ota(httpd_req_t *r)
{
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "no OTA partition");
    if (r->content_len == 0 || r->content_len > part->size)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "bad size");
    esp_ota_handle_t h;
    esp_err_t e = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h);
    if (e != ESP_OK) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(e));
    char *buf = malloc(4096);
    if (!buf) { esp_ota_abort(h); return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "oom"); }
    size_t left = r->content_len;
    while (left) {
        int n = httpd_req_recv(r, buf, left < 4096 ? left : 4096);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) { free(buf); esp_ota_abort(h); return ESP_FAIL; }
        if ((e = esp_ota_write(h, buf, n)) != ESP_OK) {
            free(buf); esp_ota_abort(h);
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(e));
        }
        left -= (size_t)n;
    }
    free(buf);
    if ((e = esp_ota_end(h)) != ESP_OK)   /* validates the image */
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, esp_err_to_name(e));
    if ((e = esp_ota_set_boot_partition(part)) != ESP_OK)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(e));
    ESP_LOGI(TAG, "OTA ok -> %s, rebooting", part->label);
    httpd_resp_sendstr(r, "OK, rebooting");
    static esp_timer_handle_t t;
    const esp_timer_create_args_t ta = { .callback = reboot_cb, .name = "reboot" };
    if (!t && esp_timer_create(&ta, &t) == ESP_OK) esp_timer_start_once(t, 1500 * 1000);
    return ESP_OK;
}

/* ------------------------------------------------------------- server */

void net_web_start(void)
{
    if (s_srv) return;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 6144;
    c.recv_wait_timeout = 10;
    if (httpd_start(&s_srv, &c) != ESP_OK) { s_srv = NULL; ESP_LOGE(TAG, "httpd start failed"); return; }
    static const httpd_uri_t uris[] = {
        { .uri = "/", .method = HTTP_GET, .handler = h_index },
        { .uri = "/api/status", .method = HTTP_GET, .handler = h_status },
        { .uri = "/api/config", .method = HTTP_POST, .handler = h_config },
        { .uri = "/ota", .method = HTTP_POST, .handler = h_ota },
    };
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) httpd_register_uri_handler(s_srv, &uris[i]);
    ESP_LOGI(TAG, "web config up");
}

void net_web_stop(void)
{
    if (!s_srv) return;
    httpd_stop(s_srv);
    s_srv = NULL;
}
