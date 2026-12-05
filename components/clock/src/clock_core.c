#include <stdlib.h>
#include <string.h>
#include "clock.h"

#ifdef ESP_PLATFORM
#include "esp_timer.h"
static uint32_t default_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
bool clock_rtc_write(int64_t epoch);   /* clock_rtc_esp.c */
#else
static uint32_t s_fake;
static uint32_t default_ms(void) { return s_fake; }
#endif

static uint32_t (*s_ms)(void) = default_ms;
static int64_t s_base;          /* epoch at s_base_ms */
static uint32_t s_base_ms;
static clock_src_t s_src;

void clock_set_ms_source(uint32_t (*now_ms)(void)) { s_ms = now_ms ? now_ms : default_ms; }
clock_src_t clock_source(void) { return s_src; }

/* Howard Hinnant's days_from_civil */
static int64_t days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}

int64_t clock_epoch_from(uint16_t y, uint8_t mon, uint8_t d, uint8_t hh, uint8_t mm, uint8_t ss)
{
    return days_from_civil(y, mon, d) * 86400 + hh * 3600 + mm * 60 + ss;
}

void clock_tm_from(int64_t e, clock_tm_t *o)
{
    int64_t z = e >= 0 ? e / 86400 : (e - 86399) / 86400;
    int64_t sod = e - z * 86400;
    o->hh = (uint8_t)(sod / 3600); o->mm = (uint8_t)(sod / 60 % 60); o->ss = (uint8_t)(sod % 60);
    o->wday = (uint8_t)((z + 4) % 7 + 7) % 7;   /* 1970-01-01 was a Thursday */
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)(yoe + era * 400);
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    o->year = (uint16_t)(y + (m <= 2));
    o->mon = (uint8_t)m;
    o->day = (uint8_t)d;
}

static int64_t last_sunday_0100(uint16_t y, uint8_t mon)
{
    int64_t e = clock_epoch_from(y, mon, 31, 1, 0, 0);   /* March and October have 31 days */
    clock_tm_t t;
    clock_tm_from(e, &t);
    return e - (int64_t)t.wday * 86400;
}

bool clock_eu_dst(int64_t utc)
{
    clock_tm_t t;
    clock_tm_from(utc, &t);
    return utc >= last_sunday_0100(t.year, 3) && utc < last_sunday_0100(t.year, 10);
}

bool clock_utc(int64_t *epoch)
{
    if (s_src == CLOCK_NONE) return false;
    *epoch = s_base + (int64_t)((uint32_t)(s_ms() - s_base_ms) / 1000);
    return true;
}

void clock_set_utc(int64_t epoch, clock_src_t src)
{
    int64_t cur;
    bool had = clock_utc(&cur);
    s_base = epoch;
    s_base_ms = s_ms();
    s_src = src;
#ifdef ESP_PLATFORM
    if (src == CLOCK_GNSS && (!had || cur - epoch > 2 || epoch - cur > 2)) clock_rtc_write(epoch);
#else
    (void)had; (void)cur;
#endif
}

bool clock_local(clock_tm_t *out)
{
    int64_t e;
    if (!clock_utc(&e)) return false;
    clock_tm_from(e + (clock_eu_dst(e) ? 7200 : 3600), out);
    return true;
}

bool clock_parse_build_date(const char *s, uint16_t *y, uint8_t *mon, uint8_t *d)
{
    static const char m[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    if (!s || strlen(s) != 11) return false;
    int mi = -1;
    for (int i = 0; i < 12; i++)
        if (!strncmp(s, m + i * 3, 3)) mi = i;
    int dd = atoi(s + 4), yy = atoi(s + 7);
    if (mi < 0 || dd < 1 || dd > 31 || yy < 2000) return false;
    *y = (uint16_t)yy;
    *mon = (uint8_t)(mi + 1);
    *d = (uint8_t)dd;
    return true;
}

void clock_build_date(uint16_t *y, uint8_t *mon, uint8_t *d)
{
    if (!clock_parse_build_date(__DATE__, y, mon, d)) { *y = 2026; *mon = 1; *d = 1; }
}
