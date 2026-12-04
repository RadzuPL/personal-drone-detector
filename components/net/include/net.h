/*
 * Networking (ESP-IDF only): Wi-Fi client / hotspot, the web config page
 * and OTA upload. Wi-Fi is shared with the Remote ID receiver, which keeps
 * promiscuous mode on and stops channel hopping while a link is up.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { NETM_OFF = 0, NETM_STA, NETM_AP } net_mode_e;   /* same order as app_state net_mode_t */

typedef struct {
    net_mode_e mode;
    bool connected;        /* STA: got IP. AP: running */
    char ip[16];
    char ssid[33];         /* STA: network joined. AP: own SSID */
    char pass[24];         /* AP only: hotspot password, shown on the device */
    int8_t rssi;           /* STA */
    uint8_t clients;       /* AP */
} net_info_t;

/** Init netif, event loop and the Wi-Fi driver (STA mode, idle). Call once, early. */
void net_init(const char *fw_version);
void net_set_mode(net_mode_e m);
void net_get_info(net_info_t *out);
/** True once after the web page changed device settings in NVS. */
bool net_take_cfg_dirty(void);

#ifdef __cplusplus
}
#endif
