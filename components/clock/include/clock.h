/*
 * Wall clock: PCF85063 RTC at boot, corrected from GNSS UTC once a fix
 * has a date. Local time is Central European (CET / CEST with EU DST rules).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint16_t year; uint8_t mon, day, hh, mm, ss, wday; } clock_tm_t;   /* wday 0 = Sunday */

typedef enum { CLOCK_NONE = 0, CLOCK_RTC, CLOCK_GNSS } clock_src_t;

void clock_set_ms_source(uint32_t (*now_ms)(void));
/** Set UTC from seconds since 1970. Writes the RTC (ESP) when it drifted > 2 s. */
void clock_set_utc(int64_t epoch, clock_src_t src);
/** Current UTC epoch; false if never set. */
bool clock_utc(int64_t *epoch);
bool clock_local(clock_tm_t *out);
clock_src_t clock_source(void);

/* calendar helpers (exposed for tests) */
int64_t clock_epoch_from(uint16_t y, uint8_t mon, uint8_t d, uint8_t hh, uint8_t mm, uint8_t ss);
void clock_tm_from(int64_t epoch, clock_tm_t *out);
bool clock_eu_dst(int64_t utc_epoch);

#ifdef ESP_PLATFORM
/** Read the PCF85063 on an already installed I2C port (legacy driver). */
bool clock_rtc_start(int port);
#endif

#ifdef __cplusplus
}
#endif
