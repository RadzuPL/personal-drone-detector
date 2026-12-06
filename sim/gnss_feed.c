/* Synthetic NEO-6M: 1 Hz NMEA (GGA/RMC/GSA/GSV/PUBX) for a rider moving
 * north-east at ~24 km/h around Warsaw. Drives the real parser. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "gnss.h"

static const struct { int prn, el, az, snr; bool used; } sats[] = {
    { 2, 67, 45, 44, true }, { 5, 41, 290, 38, true }, { 7, 25, 120, 33, true }, { 9, 12, 200, 24, false },
    { 13, 55, 170, 41, true }, { 15, 33, 75, 36, true }, { 18, 8, 330, 0, false }, { 20, 18, 250, 29, true },
    { 24, 72, 300, 45, true }, { 29, 15, 20, 21, false }, { 30, 47, 220, 40, true },
};
#define NS ((int)(sizeof sats / sizeof sats[0]))

static void send(const char *body)
{
    char b[128];
    snprintf(b, sizeof b, "$%s", body);
    gnss_nmea_finish(b, sizeof b);
    gnss_feed_line(b);
}

static void ddmm(double v, int lon, char *out, size_t n)
{
    double a = fabs(v);
    int d = (int)a;
    snprintf(out, n, lon ? "%03d%08.5f" : "%02d%08.5f", d, (a - d) * 60);
}

bool sim_gnss_searching;   /* receiver sees weak satellites, no time yet */

void sim_gnss_second(int t)
{
    if (sim_gnss_searching) {
        send("GPRMC,,V,,,,,,,,,,N");
        send("GPGGA,,,,,,0,00,99.99,,,,,,");
        send("GPGSA,A,1,,,,,,,,,,,,,99.99,99.99,99.99");
        send("PUBX,00,,,,,,0.0,NF,5303302,3750001,0.000,0.00,0.000,,99.99,99.99,99.99,0,0,0");
        send(t & 1 ? "GPGSV,1,1,03,05,,,21,13,,,,24,,,17" : "GPGSV,1,1,03,05,,,,13,,,19,24,,,");
        return;
    }
    double lat = 52.2297 + t * 0.000047, lon = 21.0122 + t * 0.000068;   /* ~6.7 m/s */
    char la[16], lo[16], b[128];
    ddmm(lat, 0, la, sizeof la);
    ddmm(lon, 1, lo, sizeof lo);
    int hh = 14, mm = 30 + t / 60, ss = t % 60;
    if (t < 2) {   /* cold start: receiver knows the time of day, nothing else */
        snprintf(b, sizeof b, "GPRMC,%02d%02d%02d.00,V,,,,,,,,,,N", hh, mm, ss);
        send(b);
        snprintf(b, sizeof b, "GPGGA,%02d%02d%02d.00,,,,,0,00,99.99,,,,,,", hh, mm, ss);
        send(b);
        return;
    }

    snprintf(b, sizeof b, "GPRMC,%02d%02d%02d.00,A,%s,N,%s,E,12.96,44.6,040126,,,A", hh, mm, ss, la, lo);
    send(b);
    snprintf(b, sizeof b, "GPGGA,%02d%02d%02d.00,%s,N,%s,E,1,08,0.92,104.3,M,34.5,M,,", hh, mm, ss, la, lo);
    send(b);
    char used[64] = "";
    int nu = 0;
    for (int i = 0; i < NS; i++)
        if (sats[i].used) nu += snprintf(used + nu, sizeof used - nu, "%02d,", sats[i].prn);
    for (int i = 8; i < 12; i++) nu += snprintf(used + nu, sizeof used - nu, ",");
    snprintf(b, sizeof b, "GPGSA,A,3,%s1.61,0.92,1.32", used);
    send(b);
    int msgs = (NS + 3) / 4;
    for (int m = 0; m < msgs; m++) {
        int n = snprintf(b, sizeof b, "GPGSV,%d,%d,%02d", msgs, m + 1, NS);
        for (int k = m * 4; k < m * 4 + 4 && k < NS; k++) {
            if (sats[k].snr) n += snprintf(b + n, sizeof b - n, ",%02d,%02d,%03d,%02d", sats[k].prn, sats[k].el, sats[k].az, sats[k].snr);
            else n += snprintf(b + n, sizeof b - n, ",%02d,%02d,%03d,", sats[k].prn, sats[k].el, sats[k].az);
        }
        send(b);
    }
    snprintf(b, sizeof b, "PUBX,00,%02d%02d%02d.00,%s,N,%s,E,138.8,G3,2.3,3.6,24.0,44.6,0.0,,0.92,1.32,0.8,8,0,0",
             hh, mm, ss, la, lo);
    send(b);
}
