/*
 * GNSS: NMEA 0183 parser + state for the u-blox NEO-6M.
 * Platform-agnostic core (parser, trip computer) builds on the host for the
 * simulator and unit tests; gnss_uart_start() exists only on ESP-IDF.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GNSS_MAX_SATS   32
#define GNSS_LINK_MS    3000    /* no valid sentence for this long = link lost */

typedef struct {
    uint8_t prn;
    int8_t  elev;       /* deg, -1 unknown */
    int16_t az;         /* deg, -1 unknown */
    int8_t  snr;        /* dB-Hz, -1 = not tracked */
    bool    used;       /* in the navigation solution (GSA) */
} gnss_sat_t;

typedef struct {
    bool     link;          /* receiving valid sentences             */
    uint32_t sentences;     /* valid sentences since boot            */
    uint32_t errors;        /* checksum / format errors              */

    uint8_t  fix;           /* 0/1 none, 2 = 2D, 3 = 3D (GSA)        */
    uint8_t  quality;       /* GGA: 0 none, 1 GPS, 2 DGPS, 6 DR      */
    bool     valid;         /* RMC status A                          */
    double   lat, lon;      /* degrees, + = N / E                    */
    float    alt_m;         /* above mean sea level                  */
    float    geoid_m;
    float    speed_kmh;
    float    course_deg;    /* -1 unknown                            */
    float    hdop, vdop, pdop;  /* 0 unknown                         */
    float    hacc_m, vacc_m;    /* PUBX,00 estimate, -1 unknown       */
    uint8_t  sats_used;
    uint8_t  sats_view;

    uint8_t  sat_count;
    gnss_sat_t sats[GNSS_MAX_SATS];

    bool     time_valid, date_valid;
    uint32_t time_age_ms;
    char     last_rmc[84];  /* last RMC sentence as received (diagnostics) */   /* since hh:mm:ss last came in, UINT32_MAX never */
    uint8_t  hh, mm, ss;
    uint8_t  day, mon;
    uint16_t year;

    /* Trip computer (reset with gnss_trip_reset) */
    float    trip_km;
    float    max_kmh;
    float    avg_kmh;       /* moving average */
    uint32_t moving_s;
} gnss_data_t;

/** Millisecond clock used for link timeout. Defaults to a counter that only
 *  advances on gnss_feed_line(); platforms should provide a real one. */
void gnss_set_clock(uint32_t (*now_ms)(void));

/** Feed one NMEA sentence (with or without trailing CR/LF). Thread-safe. */
bool gnss_feed_line(const char *line);

/** Copy the current state. Thread-safe. */
void gnss_get(gnss_data_t *out);

void gnss_trip_reset(void);

/** Lat/lon to 6-char Maidenhead locator (buf >= 7). */
void gnss_maidenhead(double lat, double lon, char *buf);

/** Append "*HH\r\n" checksum to an NMEA body that starts with '$'. */
void gnss_nmea_finish(char *buf, unsigned size);

#ifdef ESP_PLATFORM
/** Start the UART reader task (also polls PUBX,00 once per second). */
void gnss_uart_start(int uart_num, int tx_pin, int rx_pin, int baud);
#endif

#ifdef __cplusplus
}
#endif
