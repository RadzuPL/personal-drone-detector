/* Host tests: calendar math and EU summer time. */
#include <stdio.h>
#include "clock.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static uint32_t t_ms;
static uint32_t clk(void) { return t_ms; }

int main(void)
{
    CHECK(clock_epoch_from(1970, 1, 1, 0, 0, 0) == 0);
    CHECK(clock_epoch_from(2026, 12, 4, 1, 30, 0) == 1796347800LL);
    CHECK(clock_epoch_from(2000, 2, 29, 12, 0, 0) == 951825600LL);
    clock_tm_t t;
    clock_tm_from(951825600LL, &t);
    CHECK(t.year == 2000 && t.mon == 2 && t.day == 29 && t.hh == 12 && t.wday == 2);   /* Tuesday */
    clock_tm_from(1796347800LL, &t);
    CHECK(t.year == 2026 && t.mon == 12 && t.day == 4 && t.hh == 1 && t.mm == 30 && t.wday == 5);   /* Friday */
    CHECK(!clock_eu_dst(1774745999LL));   /* 2026-03-29 00:59:59 UTC */
    CHECK(clock_eu_dst(1774746000LL));    /* 01:00:00 UTC: CEST starts */
    CHECK(clock_eu_dst(1792889999LL));    /* 2026-10-25 00:59:59 UTC */
    CHECK(!clock_eu_dst(1792890000LL));   /* CET again */

    clock_set_ms_source(clk);
    CHECK(!clock_local(&t));
    clock_set_utc(1796347800LL, CLOCK_GNSS);
    t_ms += 61500;
    CHECK(clock_local(&t));
    CHECK(t.hh == 2 && t.mm == 31 && t.ss == 1);   /* CET = UTC+1 */
    clock_set_utc(1782000000LL, CLOCK_GNSS);       /* 2026-06-21 00:00 UTC */
    clock_local(&t);
    CHECK(t.hh == 2 && t.mon == 6);                /* CEST = UTC+2 */
    {
        uint16_t y; uint8_t m, d;
        CHECK(clock_parse_build_date("Dec  5 2026", &y, &m, &d) && y == 2026 && m == 12 && d == 5);
        CHECK(clock_parse_build_date("Mar 29 2027", &y, &m, &d) && y == 2027 && m == 3 && d == 29);
        CHECK(!clock_parse_build_date("Foo  1 2026", &y, &m, &d));
        clock_build_date(&y, &m, &d);
        CHECK(y >= 2026);
    }
    printf("clock tests: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails != 0;
}
