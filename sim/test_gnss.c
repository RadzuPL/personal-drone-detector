/* Host unit tests for the NMEA parser (components/gnss). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gnss.h"

static int fails;
#define T(cond) do { if (!(cond)) { printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); fails++; } } while (0)
#define NEAR(a, b, eps) T(fabs((double)(a) - (double)(b)) < (eps))

static void feed(const char *body)
{
    char b[128];
    snprintf(b, sizeof b, "$%s", body);
    gnss_nmea_finish(b, sizeof b);
    T(gnss_feed_line(b));
}

int main(void)
{
    gnss_data_t d;

    /* real-world sentences with their original checksums */
    T(gnss_feed_line("$GPGGA,092750.000,5321.6802,N,00630.3372,W,1,8,1.03,61.7,M,55.2,M,,*76\r\n"));
    T(gnss_feed_line("$GPRMC,092750.000,A,5321.6802,N,00630.3372,W,0.02,31.66,280511,,,A*43"));
    T(gnss_feed_line("$GPGSA,A,3,10,07,05,02,29,04,08,13,,,,,1.72,1.03,1.38*0A"));
    T(!gnss_feed_line("$GPGGA,092750.000,5321.6802,N,00630.3372,W,1,8,1.03,61.7,M,55.2,M,,*77"));
    T(!gnss_feed_line("garbage"));
    gnss_get(&d);
    T(d.link);
    T(d.valid);
    T(d.fix == 3);
    T(d.quality == 1);
    NEAR(d.lat, 53.361337, 1e-5);
    NEAR(d.lon, -6.505620, 1e-5);
    NEAR(d.alt_m, 61.7, 1e-3);
    NEAR(d.hdop, 1.03, 1e-3);
    NEAR(d.pdop, 1.72, 1e-3);
    T(d.sats_used == 8);
    T(d.hh == 9 && d.mm == 27 && d.ss == 50);
    T(d.day == 28 && d.mon == 5 && d.year == 2011);
    T(d.errors == 2);

    /* GSV cycle: 2 messages, committed on the last one; used flags from GSA */
    feed("GPGSV,2,1,05,10,63,137,17,07,61,098,15,05,59,290,20,08,54,157,30");
    gnss_get(&d);
    T(d.sat_count == 0);                 /* not committed yet */
    feed("GPGSV,2,2,05,31,10,020,");
    gnss_get(&d);
    T(d.sat_count == 5);
    T(d.sats_view == 5);
    T(d.sats[0].prn == 10 && d.sats[0].elev == 63 && d.sats[0].az == 137 && d.sats[0].snr == 17);
    T(d.sats[0].used);                   /* 10 is in GSA list */
    T(!d.sats[4].used);                  /* 31 is not */
    T(d.sats[4].snr == -1);              /* empty SNR = not tracked */

    /* PUBX,00 accuracy */
    feed("PUBX,00,092751.00,5321.68020,N,00630.33720,W,61.7,G3,2.1,3.4,0.037,31.66,0.0,,1.03,1.38,0.9,8,0,0");
    gnss_get(&d);
    NEAR(d.hacc_m, 2.1, 1e-3);
    NEAR(d.vacc_m, 3.4, 1e-3);

    /* trip: 10 s heading north at 36 km/h (= 10 m/s, 0.1 km total) */
    gnss_trip_reset();
    for (int s = 0; s <= 10; s++) {
        double lat = 52.0 + s * (10.0 / 111195.0);   /* 10 m per second */
        int deg = (int)lat;
        char b[128];
        snprintf(b, sizeof b, "GPRMC,1200%02d.00,A,%02d%08.5f,N,02100.00000,E,19.438,0.0,040126,,,A",
                 s, deg, (lat - deg) * 60);
        feed(b);
    }
    gnss_get(&d);
    NEAR(d.trip_km, 0.100, 0.002);
    NEAR(d.max_kmh, 36.0, 0.1);
    NEAR(d.avg_kmh, 36.0, 1.0);
    T(d.moving_s == 10);

    /* time handling: empty fields keep the old time, junk is refused, ZDA dates */
    feed("GPRMC,,V,,,,,,,,,,N");
    gnss_get(&d);
    T(d.hh == 12 && d.time_valid);            /* still the last good time */
    feed("GPGGA,2a5961.00,,,,,0,00,99.99,,,,,,");
    feed("GPGGA,246000.00,,,,,0,00,99.99,,,,,,");
    gnss_get(&d);
    T(d.hh == 12);
    feed("GPRMC,101530.00,V,,,,,,,,,,N");      /* no fix, no date: time only */
    gnss_get(&d);
    T(d.hh == 10 && d.mm == 15 && d.ss == 30 && d.time_age_ms < 1000);
    feed("GPZDA,101531.00,05,12,2026,00,00");
    gnss_get(&d);
    T(d.date_valid && d.year == 2026 && d.mon == 12 && d.day == 5 && d.ss == 31);
    feed("GPRMC,101532.00,V,,,,,,,,991326,,,N");   /* impossible date ignored */
    gnss_get(&d);
    T(d.year == 2026 && d.mon == 12 && d.day == 5);
    T(!strncmp(d.last_rmc, "$GPRMC,101532.00,V", 18));

    char loc[8];
    gnss_maidenhead(52.2297, 21.0122, loc);   /* Warsaw */
    T(!strcmp(loc, "KO02mf"));

    printf("gnss tests: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}
