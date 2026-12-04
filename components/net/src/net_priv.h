#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "net.h"

extern const char *net_fw_version;
bool net_nvs_get_str(const char *key, char *out, size_t n);
void net_nvs_set_str(const char *key, const char *v);
void net_mark_cfg_dirty(void);
/** Re-apply a mode from outside the HTTP server task (deferred via esp_timer). */
void net_request_mode(net_mode_e m);

void net_web_start(void);
void net_web_stop(void);
void net_web_stop_if(net_mode_e only_in_mode);
