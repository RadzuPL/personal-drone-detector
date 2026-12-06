#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gnss.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define LOCK()   taskENTER_CRITICAL(&s_mux)
#define UNLOCK() taskEXIT_CRITICAL(&s_mux)
#else
#define LOCK()
#define UNLOCK()
#endif

#define MAX_FIELDS 24

static gnss_data_t s_d = { .course_deg = -1, .hacc_m = -1, .vacc_m = -1 };
static uint32_t s_last_ok_ms;
static bool s_ever_ok;
static uint32_t s_fake_ms;
static uint32_t fake_clock(void) { return s_fake_ms; }
static uint32_t (*s_now)(void) = fake_clock;

/* GSV collection: committed when the last message of a cycle arrives */
static gnss_sat_t s_gsv[GNSS_MAX_SATS];
static uint8_t s_gsv_n;
static uint8_t s_used_prn[12];
static uint8_t s_used_n;

/* trip */
static bool s_trip_have_last;
static double s_trip_lat, s_trip_lon;
static int32_t s_trip_last_tod = -1;

void gnss_set_clock(uint32_t (*now_ms)(void)) { s_now = now_ms ? now_ms : fake_clock; }

/* ------------------------------------------------------------- helpers */

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

void gnss_nmea_finish(char *buf, unsigned size)
{
    uint8_t cs = 0;
    for (const char *p = buf + 1; *p; p++) cs ^= (uint8_t)*p;
    size_t n = strlen(buf);
    snprintf(buf + n, size > n ? size - n : 0, "*%02X\r\n", cs);
}

/* Split in place; empty fields become "". Returns field count. */
static int split(char *s, char **f)
{
    int n = 0;
    f[n++] = s;
    for (; *s && n < MAX_FIELDS; s++) {
        if (*s == ',') {
            *s = 0;
            f[n++] = s + 1;
        }
    }
    return n;
}

static double ddmm(const char *v, const char *hemi)
{
    if (!*v) return NAN;
    double x = atof(v);
    int deg = (int)(x / 100);
    double d = deg + (x - deg * 100) / 60.0;
    if (*hemi == 'S' || *hemi == 'W') d = -d;
    return d;
}

static float fnum(const char *v, float def) { return *v ? (float)atof(v) : def; }

static uint32_t s_time_ms;          /* s_now() when hh:mm:ss last updated */

static int dig2(const char *v)
{
    return v[0] >= '0' && v[0] <= '9' && v[1] >= '0' && v[1] <= '9' ? (v[0] - '0') * 10 + v[1] - '0' : -1;
}

/* hhmmss[.sss]; an empty field (receiver has no time yet) leaves the old value */
static void parse_time(const char *v)
{
    if (strlen(v) < 6) return;
    int h = dig2(v), m = dig2(v + 2), sec = dig2(v + 4);
    if (h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec > 60) return;
    s_d.hh = (uint8_t)h;
    s_d.mm = (uint8_t)m;
    s_d.ss = (uint8_t)(sec > 59 ? 59 : sec);
    s_d.time_valid = true;
    s_time_ms = s_now();
}

static void set_date(int d, int mon, int y)
{
    if (d < 1 || d > 31 || mon < 1 || mon > 12) return;
    s_d.day = (uint8_t)d;
    s_d.mon = (uint8_t)mon;
    s_d.year = (uint16_t)y;
    s_d.date_valid = true;
}

static double haversine_km(double la1, double lo1, double la2, double lo2)
{
    const double R = 6371.0088, k = M_PI / 180.0;
    double dla = (la2 - la1) * k, dlo = (lo2 - lo1) * k;
    double a = sin(dla / 2) * sin(dla / 2) + cos(la1 * k) * cos(la2 * k) * sin(dlo / 2) * sin(dlo / 2);
    return 2 * R * atan2(sqrt(a), sqrt(1 - a));
}

static void trip_update(void)
{
    if (!s_d.valid || !s_d.time_valid) return;
    int32_t tod = s_d.hh * 3600 + s_d.mm * 60 + s_d.ss;
    int32_t dt = s_trip_last_tod >= 0 ? tod - s_trip_last_tod : 0;
    if (dt < 0) dt += 86400;
    s_trip_last_tod = tod;

    if (s_d.speed_kmh > s_d.max_kmh) s_d.max_kmh = s_d.speed_kmh;
    /* below ~2 km/h a stationary receiver just wanders: don't count it */
    if (s_d.speed_kmh >= 2.0f && s_trip_have_last && dt > 0 && dt < 10) {
        s_d.trip_km += (float)haversine_km(s_trip_lat, s_trip_lon, s_d.lat, s_d.lon);
        s_d.moving_s += (uint32_t)dt;
    }
    s_trip_lat = s_d.lat;
    s_trip_lon = s_d.lon;
    s_trip_have_last = true;
    s_d.avg_kmh = s_d.moving_s ? s_d.trip_km / (s_d.moving_s / 3600.0f) : 0;
}

void gnss_trip_reset(void)
{
    LOCK();
    s_d.trip_km = s_d.max_kmh = s_d.avg_kmh = 0;
    s_d.moving_s = 0;
    s_trip_have_last = false;
    UNLOCK();
}

static void mark_used(void)
{
    for (int i = 0; i < s_d.sat_count; i++) {
        s_d.sats[i].used = false;
        for (int k = 0; k < s_used_n; k++)
            if (s_d.sats[i].prn == s_used_prn[k]) s_d.sats[i].used = true;
    }
}

/* --------------------------------------------------------- sentences */

static void on_gga(char **f, int n)
{
    if (n < 12) return;
    parse_time(f[1]);
    s_d.quality = (uint8_t)atoi(f[6]);
    s_d.sats_used = (uint8_t)atoi(f[7]);
    s_d.hdop = fnum(f[8], 0);
    if (s_d.quality > 0) {
        s_d.lat = ddmm(f[2], f[3]);
        s_d.lon = ddmm(f[4], f[5]);
        s_d.alt_m = fnum(f[9], 0);
        s_d.geoid_m = fnum(f[11], 0);
    }
}

static void on_rmc(char **f, int n)
{
    if (n < 10) return;
    parse_time(f[1]);
    s_d.valid = f[2][0] == 'A';
    if (s_d.valid) {
        s_d.lat = ddmm(f[3], f[4]);
        s_d.lon = ddmm(f[5], f[6]);
    }
    s_d.speed_kmh = s_d.valid ? fnum(f[7], 0) * 1.852f : 0;
    s_d.course_deg = s_d.valid && *f[8] ? fnum(f[8], -1) : -1;
    if (strlen(f[9]) == 6 && dig2(f[9] + 4) >= 0)
        set_date(dig2(f[9]), dig2(f[9] + 2), 2000 + dig2(f[9] + 4));
    trip_update();
}

/* $xxZDA,hhmmss.ss,dd,mm,yyyy,zh,zm: full four-digit year */
static void on_zda(char **f, int n)
{
    if (n < 5) return;
    parse_time(f[1]);
    if (strlen(f[2]) == 2 && strlen(f[3]) == 2 && strlen(f[4]) == 4 && dig2(f[4]) >= 0 && dig2(f[4] + 2) >= 0)
        set_date(dig2(f[2]), dig2(f[3]), dig2(f[4]) * 100 + dig2(f[4] + 2));
}

static void on_gsa(char **f, int n)
{
    if (n < 18) return;
    s_d.fix = (uint8_t)atoi(f[2]);
    s_used_n = 0;
    for (int i = 3; i <= 14; i++)
        if (*f[i] && s_used_n < 12) s_used_prn[s_used_n++] = (uint8_t)atoi(f[i]);
    s_d.pdop = fnum(f[15], 0);
    s_d.hdop = fnum(f[16], s_d.hdop);
    s_d.vdop = fnum(f[17], 0);
    mark_used();
    s_d.sats_used = s_used_n;
}

static void on_gsv(char **f, int n)
{
    if (n < 4) return;
    int total = atoi(f[1]), num = atoi(f[2]);
    if (num == 1) s_gsv_n = 0;
    s_d.sats_view = (uint8_t)atoi(f[3]);
    for (int i = 4; i < n; i += 4) {
        if (!*f[i]) break;
        if (s_gsv_n >= GNSS_MAX_SATS) break;
        gnss_sat_t *s = &s_gsv[s_gsv_n++];
        s->prn = (uint8_t)atoi(f[i]);
        s->elev = (int8_t)(i + 1 < n && *f[i + 1] ? atoi(f[i + 1]) : -1);
        s->az = (int16_t)(i + 2 < n && *f[i + 2] ? atoi(f[i + 2]) : -1);
        s->snr = (int8_t)(i + 3 < n && *f[i + 3] ? atoi(f[i + 3]) : -1);
        s->used = false;
    }
    if (num == total) {
        memcpy(s_d.sats, s_gsv, sizeof(gnss_sat_t) * s_gsv_n);
        s_d.sat_count = s_gsv_n;
        mark_used();
    }
}

/* $PUBX,00 (u-blox): position + accuracy estimates */
static void on_pubx00(char **f, int n)
{
    if (n < 21) return;
    s_d.hacc_m = fnum(f[9], -1);
    s_d.vacc_m = fnum(f[10], -1);
    /* NF = no fix: u-blox reports a huge accuracy then, treat as unknown */
    if (!strcmp(f[8], "NF")) s_d.hacc_m = s_d.vacc_m = -1;
}

bool gnss_feed_line(const char *line)
{
    char buf[128];
    size_t len = strcspn(line, "\r\n");
    if (s_now == fake_clock) s_fake_ms += 100;
    if (len < 8 || len >= sizeof buf || line[0] != '$') goto bad;
    memcpy(buf, line, len);
    buf[len] = 0;

    char *star = strrchr(buf, '*');
    if (!star || star[1] == 0 || star[2] == 0) goto bad;
    int h1 = hexval(star[1]), h2 = hexval(star[2]);
    if (h1 < 0 || h2 < 0) goto bad;
    uint8_t cs = 0;
    for (char *p = buf + 1; p < star; p++) cs ^= (uint8_t)*p;
    if (cs != (h1 << 4 | h2)) goto bad;
    *star = 0;

    char *f[MAX_FIELDS];
    int n = split(buf + 1, f);
    const char *id = f[0];

    LOCK();
    if (strlen(id) == 5 && !strcmp(id + 2, "RMC")) {
        size_t k = len < sizeof s_d.last_rmc ? len : sizeof s_d.last_rmc - 1;
        memcpy(s_d.last_rmc, line, k);
        s_d.last_rmc[k] = 0;
    }
    if (!strcmp(id, "PUBX")) {
        if (n > 1 && !strcmp(f[1], "00")) on_pubx00(f, n);
    } else if (strlen(id) == 5) {
        const char *t = id + 2;     /* skip talker: GP, GN, GL, GA, BD */
        if (!strcmp(t, "GGA")) on_gga(f, n);
        else if (!strcmp(t, "RMC")) on_rmc(f, n);
        else if (!strcmp(t, "ZDA")) on_zda(f, n);
        else if (!strcmp(t, "GSA")) on_gsa(f, n);
        else if (!strcmp(t, "GSV")) on_gsv(f, n);
    }
    s_d.sentences++;
    s_last_ok_ms = s_now();
    s_ever_ok = true;
    UNLOCK();
    return true;

bad:
    LOCK();
    s_d.errors++;
    UNLOCK();
    return false;
}

void gnss_get(gnss_data_t *out)
{
    uint32_t now = s_now();
    LOCK();
    *out = s_d;
    out->link = s_ever_ok && (now - s_last_ok_ms) < GNSS_LINK_MS;
    out->time_age_ms = s_d.time_valid ? now - s_time_ms : UINT32_MAX;
    UNLOCK();
    if (out->fix < 2 && out->quality > 0) out->fix = 2;   /* GGA says fix but no GSA yet */
    if (!out->link) out->fix = 0;
}

void gnss_maidenhead(double lat, double lon, char *b)
{
    double x = lon + 180.0, y = lat + 90.0;
    if (x < 0) x = 0;
    if (x >= 360) x = 359.9999;
    if (y < 0) y = 0;
    if (y >= 180) y = 179.9999;
    b[0] = (char)('A' + (int)(x / 20));
    b[1] = (char)('A' + (int)(y / 10));
    b[2] = (char)('0' + (int)fmod(x / 2, 10));
    b[3] = (char)('0' + (int)fmod(y, 10));
    b[4] = (char)('a' + (int)fmod(x * 12, 24));
    b[5] = (char)('a' + (int)fmod(y * 24, 24));
    b[6] = 0;
}
