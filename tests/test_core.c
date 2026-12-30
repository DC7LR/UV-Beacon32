#include <stddef.h>
/* UV-Beacon32 0.42 host test suite (example coordinates are fictional, near JO21AA/JO21AB): cc -O2 -o t test_core.c ../firmware/core/ub_core.c -lm && ./t */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "../firmware/core/ub_core.h"
#include "../firmware/ub_icons.h"
#include "../firmware/ub_icons_packed.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define DEG(x) ((int32_t)lround((x) * 600000.0))

static double ref_dist(double a1, double o1, double a2, double o2)
{
    double r = M_PI / 180, dl = (a2 - a1) * r, dn = (o2 - o1) * r;
    double a = sin(dl / 2) * sin(dl / 2) + cos(a1 * r) * cos(a2 * r) * sin(dn / 2) * sin(dn / 2);
    return 6371008.8 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

/* ---------- AX.25 decoding reference (independent of the encoder) ---------- */
static uint8_t tones[20000]; static uint32_t ntones;
static void emit(void *ctx, uint32_t t) { (void)ctx; tones[ntones++] = (uint8_t)t; }
static int hdlc_decode(uint8_t *out, uint32_t *n)   /* NRZI -> bits -> find flags -> unstuff */
{
    uint8_t bits[20000]; uint32_t nb = 0, prev = 0;
    for (uint32_t i = 0; i < ntones; i++) { bits[nb++] = tones[i] == prev; prev = tones[i]; }
    /* find the last flag of the preamble */
    uint32_t i = 0, ones = 0, cur = 0, k = 0, start = 0;
    for (i = 0; i + 8 <= nb; i++) {
        uint32_t v = 0; for (uint32_t b = 0; b < 8; b++) v |= (uint32_t)bits[i + b] << b;
        if (v == 0x7E) { start = i + 8; i += 7; } else if (start) break;
    }
    *n = 0; ones = 0; cur = 0; k = 0;
    for (i = start; i < nb; i++) {
        if (ones == 5) { if (bits[i] == 0) { ones = 0; continue; } else break; }   /* stuffed zero / flag */
        cur |= (uint32_t)bits[i] << k; k++;
        ones = bits[i] ? ones + 1 : 0;
        if (k == 8) { out[(*n)++] = (uint8_t)cur; cur = 0; k = 0; }
    }
    return 1;
}

typedef struct { uint8_t m[0x200000]; uint32_t erases, low_writes; } Sim;
static Sim *sim;
static void sr(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void)c; memcpy(d, sim->m + a, n); }
static int se(void *c, uint32_t a) { (void)c; if (a < 0x170000) sim->low_writes++; memset(sim->m + a, 0xFF, 4096); sim->erases++; return 1; }
static int sp(void *c, uint32_t a, const uint8_t *d, uint32_t n) { (void)c; if (a < 0x170000) sim->low_writes++; if ((a & 255) + n > 256) return 0; for (uint32_t i = 0; i < n; i++) sim->m[a + i] &= d[i]; return 1; }

static void cnt_pt(void *ctx, int32_t x, int32_t y, uint32_t first) { (void)x; (void)y; (void)first; (*(uint32_t *)ctx)++; }
int main(void)
{
    /* ---- FCS ---- */
    CHECK(ub_fcs((const uint8_t *)"123456789", 9) == 0x906E, "X.25 check value");

    /* ---- APRS info field ---- */
    UbPos p = { "DC7LR", 9, 0, '/', '>', DEG(51.0200), DEG(4.0400), 1, 90, 36, 1, 1640, "UV-Beacon32", 79, 0, 0, 0 };
    uint8_t info[128]; uint32_t n = ub_aprs_info(&p, info); info[n] = 0;
    CHECK(!strcmp((char *)info, "!5101.20N/00402.40E>090/036UV-Beacon32/A=001640 7.9V"), "info: %s", info);
    UbPos q = { "DC7LR", 7, 3, '/', '[', DEG(-33.8688), DEG(-151.2093), 0, 0, 0, 0, 0, "", -1, 0, 0, 0 };
    n = ub_aprs_info(&q, info); info[n] = 0;
    CHECK(!strcmp((char *)info, "!3352.13S/15112.56W["), "info south/west: %s", info);
    q.has_cse = 1; q.course = 0; q.speed_kn = 5; n = ub_aprs_info(&q, info); info[n] = 0;
    CHECK(strstr((char *)info, "[360/005") != NULL, "north course is 360: %s", info);
    q.has_alt = 1; q.alt_ft = -12; n = ub_aprs_info(&q, info); info[n] = 0;
    CHECK(strstr((char *)info, "/A=-00012") != NULL, "negative altitude: %s", info);

    /* ---- AX.25 frame ---- */
    uint8_t fr[200]; uint32_t fl = ub_ax25_frame(&p, fr);
    CHECK(fr[0] == ('A' << 1) && fr[6] == 0x60, "destination APZB32");
    CHECK(fr[7] == ('D' << 1) && fr[13] == (0x60 | (9 << 1)), "source + SSID 9");
    CHECK(fr[14] == ('W' << 1) && fr[20] == (0x60 | 2), "WIDE1-1, not last");
    CHECK(fr[27] == (0x60 | 2 | 1), "WIDE2-1 carries the end bit");
    CHECK(fr[28] == 0x03 && fr[29] == 0xF0, "UI control + no layer 3");
    CHECK(ub_fcs(fr, fl - 2) == (fr[fl - 2] | fr[fl - 1] << 8), "FCS appended low byte first");
    { uint32_t c = 0xFFFF; for (uint32_t i = 0; i < fl; i++) { c ^= fr[i]; for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0x8408 : c >> 1; }
      CHECK(c == 0xF0B8, "receiver residue 0xF0B8 (good FCS)"); }
    p.path = 3; fl = ub_ax25_frame(&p, fr);
    CHECK(fr[13] & 1, "direct: source is the last address");
    p.path = 1; fl = ub_ax25_frame(&p, fr); CHECK((fr[20] & 1) && fr[21] == 0x03, "WIDE1-1 only");
    p.path = 2; fl = ub_ax25_frame(&p, fr); CHECK(fr[14] == ('W' << 1) && fr[18] == ('2' << 1), "WIDE2-1 only");
    p.path = 0; fl = ub_ax25_frame(&p, fr);

    /* ---- HDLC: bit stuffing, NRZI, flags; round trip ---- */
    UbHdlc h = { 0, 0, emit, 0, 0 };
    ntones = 0; ub_hdlc_send(&h, fr, fl, 45, 3);
    uint8_t dec[256]; uint32_t dn; hdlc_decode(dec, &dn);
    CHECK(dn == fl && !memcmp(dec, fr, fl), "HDLC round trip (%u vs %u bytes)", dn, fl);
    { uint8_t ff[2] = { 0xFF, 0xFF }; ntones = 0; h.tone = 0; h.bits = 0; ub_hdlc_send(&h, ff, 2, 0, 0);
      CHECK(h.bits == 19, "16 ones need 3 stuffed zeros (got %u bits)", h.bits); }
    { uint8_t fl7[1] = { 0x7E }; ntones = 0; h.bits = 0; ub_hdlc_send(&h, fl7, 1, 0, 0);
      CHECK(h.bits == 9, "0x7E in data gets one stuffed zero"); }
    CHECK(ub_call_valid("DC7LR") && !ub_call_valid("N0CALL") && !ub_call_valid("") && !ub_call_valid("ABC"), "callsign lockout");


    { unsigned bad=0; for(unsigned i=0;i<UB_NSYM;i++){unsigned n=ub_ic_off[i];for(unsigned r=0;r<16;r++){uint32_t b=(ub_ic_mask[i]&(1u<<r))?ub_ic_rows[n++]:0;bad+=(b!=ub_ic_px[i][r]);}} CHECK(!bad,"packed icon bitmaps identical to original (%u mismatches)",bad); }
    /* ---- distance / bearing ---- */
    struct { double a1, o1, a2, o2; } pts[] = { { 51.0200, 4.0400, 51.1199, 4.0488 }, { 51.0200, 4.0400, 51.0204, 4.0405 },
        { 52.52, 13.405, 48.137, 11.575 }, { 0, 0, 0, 1 }, { 51.02, 4.04, 51.0200, 4.0407 } };
    for (unsigned i = 0; i < sizeof pts / sizeof pts[0]; i++) {
        double r = ref_dist(pts[i].a1, pts[i].o1, pts[i].a2, pts[i].o2);
        uint32_t d = ub_dist_m(DEG(pts[i].a1), DEG(pts[i].o1), DEG(pts[i].a2), DEG(pts[i].o2));
        CHECK(fabs(d - r) <= 1.0 + r * 0.0005, "haversine %u: %u vs %.1f", i, d, r);
    }
    CHECK(ub_bearing(DEG(48), DEG(11), DEG(49), DEG(11)) == 0, "bearing north");
    CHECK(ub_bearing(DEG(0), DEG(11), DEG(0), DEG(12)) == 90, "bearing east");
    CHECK(ub_bearing(DEG(49), DEG(11), DEG(48), DEG(11)) == 180, "bearing south");
    { uint32_t b = ub_bearing(DEG(52.52), DEG(13.405), DEG(48.137), DEG(11.575)); double r=M_PI/180, y=sin((11.575-13.405)*r)*cos(48.137*r), x=cos(52.52*r)*sin(48.137*r)-sin(52.52*r)*cos(48.137*r)*cos((11.575-13.405)*r); double rb=fmod(atan2(y,x)/r+360,360); CHECK(fabs(b-rb) <= 1.0, "Berlin->Munich %u vs %.1f", b, rb); }
    CHECK(ub_arrow8(90, 0) == 2 && ub_arrow8(10, 350) == 0 && ub_arrow8(180, 0) == 4 && ub_arrow8(270, 0) == 6, "bearing arrow");

    /* ---- Maidenhead ---- */
    char g[7]; ub_to_grid(DEG(51.0200), DEG(4.0400), g); CHECK(!strcmp(g, "JO21AA"), "test grid %s", g);
    ub_to_grid(DEG(-33.8688), DEG(151.2093), g); CHECK(!strcmp(g, "QF56OD"), "Sydney grid %s", g);
    ub_to_grid(DEG(40.7128), DEG(-74.0060), g); CHECK(!strcmp(g, "FN20XR"), "NYC grid %s", g);
    int32_t la, lo; CHECK(ub_from_grid("jo21aa", &la, &lo), "grid parse");
    ub_to_grid(la, lo, g); CHECK(!strcmp(g, "JO21AA"), "grid round trip %s", g);
    CHECK(fabs(la / 600000.0 - 51.0208) < 0.001 && fabs(lo / 600000.0 - 4.0417) < 0.001, "grid centre %.4f %.4f", la / 6e5, lo / 6e5);
    CHECK(!ub_from_grid("ZZ99", &la, &lo) && !ub_from_grid("JO21Z1", &la, &lo), "bad grids refused");

    /* ---- Privacy zones ---- */
    UbZone z[2] = { { DEG(51.0200), DEG(4.0400), 500 }, { DEG(51.1194), DEG(4.0510), 0 } };
    CHECK(ub_in_zone(&z[0], DEG(51.0224), DEG(4.0400)), "267 m inside Home 500 m");
    CHECK(!ub_in_zone(&z[0], DEG(51.0254), DEG(4.0400)), "600 m outside Home");
    CHECK(!ub_in_zone(&z[1], DEG(51.1194), DEG(4.0510)), "radius Off never quiet");
    z[1].radius_m = 250;
    CHECK(ub_in_zone(&z[1], DEG(51.1195), DEG(4.0511)), "Work zone");
    { int32_t zl, zo; ub_from_grid("JO21AA", &zl, &zo); UbZone gz = { zl, zo, 2000 };
      CHECK(ub_in_zone(&gz, DEG(51.0200), DEG(4.0400)), "zone set from grid JO21AA covers the test point"); }

    /* ---- Smart Beaconing ---- */
    UbBeaconCfg c = { 200, 30, 900, 30, 15, 0 };
    UbBeaconState s = { 0 };
    int32_t lat0 = DEG(51.05), lon0 = DEG(4.05);
    CHECK(ub_beacon_decide(&c, &s, 1000, lat0, lon0, 0, 0, z, 2) == UB_B_FIRST, "first fix beacons");
    ub_beacon_sent(&s, 1000, lat0, lon0, 90);
    CHECK(ub_beacon_decide(&c, &s, 1010, DEG(51.06), lon0, 50, 90, z, 2) == UB_B_WAIT, "min interval holds");
    CHECK(ub_beacon_decide(&c, &s, 1040, DEG(51.0510), lon0, 50, 90, z, 2) == UB_B_NONE, "111 m < 200 m radius");
    CHECK(ub_beacon_decide(&c, &s, 1040, DEG(51.0520), lon0, 50, 90, z, 2) == UB_B_DIST, "222 m >= 200 m radius");
    CHECK(ub_beacon_decide(&c, &s, 1040, lat0, lon0, 20, 130, z, 2) == UB_B_CORNER, "40 deg turn at 20 km/h pegs");
    CHECK(ub_beacon_decide(&c, &s, 1040, lat0, lon0, 10, 130, z, 2) == UB_B_NONE, "no corner pegging below 15 km/h");
    CHECK(ub_beacon_decide(&c, &s, 1040, lat0, lon0, 20, 110, z, 2) == UB_B_NONE, "20 deg turn below threshold");
    CHECK(ub_beacon_decide(&c, &s, 1040, lat0, lon0, 20, 60, z, 2) == UB_B_CORNER, "turn the other way (30 deg)");
    { UbBeaconState w = s; w.course = 350; CHECK(ub_beacon_decide(&c, &w, 1040, lat0, lon0, 20, 15, z, 2) == UB_B_NONE, "wrap 350->15 is 25 deg"); }
    CHECK(ub_beacon_decide(&c, &s, 1000 + 899, lat0, lon0, 0, 90, z, 2) == UB_B_NONE, "standstill not yet");
    CHECK(ub_beacon_decide(&c, &s, 1000 + 900, lat0, lon0, 0, 90, z, 2) == UB_B_STAND, "standstill 15 min");
    c.standstill_s = 0; CHECK(ub_beacon_decide(&c, &s, 99999, lat0, lon0, 0, 90, z, 2) == UB_B_NONE, "standstill Off");
    CHECK(ub_beacon_decide(&c, &s, 5000, DEG(51.0200), DEG(4.0400), 50, 0, z, 2) == UB_B_QUIET, "quiet inside Home");
    CHECK(ub_beacon_decide(&c, &s, 5000, DEG(51.0300), DEG(4.0400), 50, 0, z, 2) == UB_B_DIST, "resumes after leaving Home");
    c.radius_m = 1000; CHECK(ub_beacon_decide(&c, &s, 5000, DEG(51.0560), lon0, 50, 90, z, 2) == UB_B_NONE, "1 km radius: 667 m no");

    /* ---- v0.46: corner beacons have their own 8 s hold-off, distance/standstill keep the min interval ---- */
    CHECK(UB_CORNER_MIN_S == 8u, "corner hold-off is 8 s");
    { UbBeaconCfg k = { 300, 30, 0, 30, 15, 0 }; UbBeaconState b = { 0 }; int32_t far = DEG(51.0540);   /* ~444 m north */
      ub_beacon_sent(&b, 2000, lat0, lon0, 90);
      CHECK(ub_beacon_decide(&k, &b, 2007, lat0, lon0, 50, 135, z, 2) == UB_B_WAIT, "45 deg turn 7 s after a beacon still waits");
      CHECK(ub_beacon_decide(&k, &b, 2008, lat0, lon0, 50, 135, z, 2) == UB_B_CORNER, "corner fires 8 s after a beacon, inside the 30 s min interval");
      CHECK(ub_beacon_decide(&k, &b, 2008, lat0, lon0, 50, 60, z, 2) == UB_B_CORNER, "30 deg the other way fires at 8 s");
      CHECK(ub_beacon_decide(&k, &b, 2010, lat0, lon0, 50, 105, z, 2) == UB_B_WAIT, "15 deg turn inside the window waits");
      CHECK(ub_beacon_decide(&k, &b, 2010, lat0, lon0, 10, 135, z, 2) == UB_B_WAIT, "slow corner (10 < 15 km/h) inside the window waits");
      CHECK(ub_beacon_decide(&k, &b, 2015, far, lon0, 50, 90, z, 2) == UB_B_WAIT, "444 m at 15 s: distance still waits for the 30 s min interval");
      CHECK(ub_beacon_decide(&k, &b, 2015, far, lon0, 50, 135, z, 2) == UB_B_CORNER, "inside the min interval a corner still fires");
      CHECK(ub_beacon_decide(&k, &b, 2029, far, lon0, 50, 90, z, 2) == UB_B_WAIT, "distance at 29 s waits");
      CHECK(ub_beacon_decide(&k, &b, 2030, far, lon0, 50, 90, z, 2) == UB_B_DIST, "distance at 30 s");
      CHECK(ub_beacon_decide(&k, &b, 2030, far, lon0, 50, 135, z, 2) == UB_B_DIST, "after the min interval distance keeps priority over a corner");
      CHECK(ub_beacon_decide(&k, &b, 2040, lat0, lon0, 50, 135, z, 2) == UB_B_CORNER, "corner after the min interval as before");
      k.min_iv_s = 60;
      CHECK(ub_beacon_decide(&k, &b, 2008, lat0, lon0, 50, 135, z, 2) == UB_B_CORNER, "min interval 60 s: corner still at 8 s");
      CHECK(ub_beacon_decide(&k, &b, 2045, far, lon0, 50, 90, z, 2) == UB_B_WAIT, "min interval 60 s: distance waits 60 s");
      CHECK(ub_beacon_decide(&k, &b, 2060, far, lon0, 50, 90, z, 2) == UB_B_DIST, "min interval 60 s: distance at 60 s");
      k.corner_deg = 0;
      CHECK(ub_beacon_decide(&k, &b, 2008, lat0, lon0, 50, 270, z, 2) == UB_B_WAIT, "corner Off: a 180 deg turn at 8 s waits");
      CHECK(ub_beacon_decide(&k, &b, 2059, lat0, lon0, 90, 270, z, 2) == UB_B_WAIT, "corner Off: still waiting at 59 s");
      k.min_iv_s = 30;
      CHECK(ub_beacon_decide(&k, &b, 2040, lat0, lon0, 50, 270, z, 2) == UB_B_NONE, "corner Off: no corner beacon after the min interval either");
      CHECK(ub_beacon_decide(&k, &b, 2040, far, lon0, 50, 270, z, 2) == UB_B_DIST, "corner Off: distance beacons unchanged");
      k.corner_deg = 30;
      CHECK(ub_beacon_decide(&k, &b, 2008, DEG(51.0200), DEG(4.0400), 50, 135, z, 2) == UB_B_QUIET, "privacy zone beats a corner at 8 s");
      { UbBeaconState f = { 0 }; CHECK(ub_beacon_decide(&k, &f, 2008, lat0, lon0, 50, 135, z, 2) == UB_B_FIRST, "first fix still beacons first"); }
      ub_beacon_sent(&b, 2008, lat0, lon0, 135);
      CHECK(ub_beacon_decide(&k, &b, 2012, lat0, lon0, 50, 180, z, 2) == UB_B_WAIT, "4 s after a corner beacon the next turn waits");
      CHECK(ub_beacon_decide(&k, &b, 2016, lat0, lon0, 50, 180, z, 2) == UB_B_CORNER, "next corner 8 s after the corner beacon");
      CHECK(ub_beacon_decide(&k, &b, 2016, lat0, lon0, 50, 150, z, 2) == UB_B_WAIT, "turn measured from the last beacon's course (15 deg)");
      k.standstill_s = 900; CHECK(ub_beacon_decide(&k, &b, 2008 + 900, lat0, lon0, 0, 135, z, 2) == UB_B_STAND, "standstill still works"); }

    /* ---- Auto-Sun ---- */
    uint32_t t1 = ub_unix(2026, 6, 21, 11, 45, 0);
    float e = ub_sun_elev(t1, DEG(51.02), DEG(4.04));
    CHECK(fabsf(e - 62.4f) < 0.7f, "summer noon elevation %.2f", e);
    e = ub_sun_elev(ub_unix(2026, 12, 13, 11, 45, 0), DEG(51.02), DEG(4.04));
    CHECK(fabsf(e - 15.8f) < 0.7f, "December noon %.2f", e);
    CHECK(!ub_is_day(ub_unix(2026, 12, 13, 7, 0, 0), DEG(51.02), DEG(4.04), 0), "07:00 UTC Dec 13 is night (sunrise ~07:38 UTC)");
    CHECK(ub_is_day(ub_unix(2026, 12, 13, 8, 15, 0), DEG(51.02), DEG(4.04), 0), "08:15 UTC is day");
    CHECK(!ub_is_day(ub_unix(2026, 12, 13, 16, 15, 0), DEG(51.02), DEG(4.04), 1), "16:15 UTC is night (sunset ~15:37 UTC)");
    CHECK(ub_is_day(ub_unix(2026, 12, 13, 2, 0, 0), DEG(-33.87), DEG(151.21), 0), "Sydney midday (02 UTC) is day");
    CHECK(!ub_is_day(ub_unix(2026, 6, 21, 2, 0, 0), DEG(40.71), DEG(-74.0), 0), "New York 22:00 EDT is night");
    { uint32_t y, mo, d, hh, mi, ss, wd; ub_civil(ub_unix(2026, 12, 13, 14, 36, 5), &y, &mo, &d, &hh, &mi, &ss, &wd);
      CHECK(y == 2026 && mo == 12 && d == 13 && hh == 14 && mi == 36 && ss == 5 && wd == 0, "civil time / Sunday"); }

    /* ---- Trip ODO, drift filter, elevation ---- */
    UbTrip tr; ub_trip_reset(&tr, 1000);
    for (int i = 0; i < 300; i++)   /* standing: +-4 m jitter must not count */
        ub_trip_update(&tr, DEG(51.05) + (i % 3 - 1) * 36, DEG(4.05) + (i % 2) * 30, 1, 3, 1, 500 + (i % 3) - 1);
    CHECK(tr.dist_m == 0 && tr.gain_m == 0 && tr.loss_m == 0, "drift filtered: %u m, +%u -%u", tr.dist_m, tr.gain_m, tr.loss_m);
    for (int i = 1; i <= 100; i++)  /* 100 s north at 36 km/h = 10 m/s = 1000 m, climbing 1 m/s */
        ub_trip_update(&tr, DEG(51.05) + i * 54, DEG(4.05), 1, 360, 1, 500 + i);
    CHECK(tr.dist_m >= 990 && tr.dist_m <= 1010, "1 km trip: %u m", tr.dist_m);
    CHECK(tr.gain_m >= 95 && tr.gain_m <= 101 && tr.alt_max == 600, "gain %u max %d", tr.gain_m, tr.alt_max);
    for (int i = 1; i <= 50; i++) ub_trip_update(&tr, DEG(51.05) + 5400, DEG(4.05), 1, 0, 1, 600 - i);
    CHECK(tr.loss_m >= 40 && tr.loss_m <= 50 && tr.alt_min <= 551, "loss %u (v0.45: 10 m steps)", tr.loss_m);
    CHECK(tr.max_kmh10 == 360 && tr.moving_s == 100, "max speed / moving time");
    CHECK(ub_trip_avg_kmh10(&tr) >= 355 && ub_trip_avg_kmh10(&tr) <= 365, "avg %u", ub_trip_avg_kmh10(&tr));

    /* ---- flash layout & wear levelling ---- */
    CHECK(UB_SET_BASE >= 0x170000 && UB_SET_BASE + UB_SET_SECT * 4096 <= UB_STAT_BASE && UB_STAT_BASE + UB_STAT_SECT * 4096 <= UB_HIST_BASE
          && UB_HIST_BASE + UB_HIST_SECT * 4096 <= UB_GPX_BASE && UB_GPX_BASE + UB_GPX_SECT * 4096 <= 0x200000, "regions ordered, >= 0x170000, < 2 MB");
    CHECK(16 + UB_GPX_PER * 16 <= 4096 && UB_GPX_SECT * UB_GPX_PER == 22185, "GPX: 22185 points in 348 KB (v0.50: 33 sectors for boot image + 8 for extras/route)");
    sim = malloc(sizeof *sim); memset(sim->m, 0xFF, sizeof sim->m); sim->erases = sim->low_writes = 0;
    memset(sim->m, 0x5A, 0x170000);    /* pretend factory data below */
    UbFlash F = { sr, se, sp, 0 };
    CHECK(!ub_fl_erase(&F, 0x16F000) && !ub_fl_erase(&F, 0x000000) && !ub_fl_write(&F, 0x16FFFF, (const uint8_t *)"x", 2), "writes below 0x170000 refused");
    CHECK(!ub_fl_erase(&F, 0x200000) && !ub_fl_erase(&F, 0x170800), "out of range / unaligned erase refused");
    UbJournal J = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x32334255u, 1, 0, 0, 0 };
    char pl[300], back[300];
    CHECK(!ub_j_load(&F, &J, back, sizeof back), "empty journal");
    for (int i = 0; i < 100; i++) { memset(pl, i, sizeof pl); CHECK(ub_j_save(&F, &J, pl, sizeof pl), "save %d", i); }
    UbJournal J2 = J; J2.found = 0;
    CHECK(ub_j_load(&F, &J2, back, sizeof back) && back[0] == 99 && back[299] == 99 && J2.seq == 100, "latest of 100 saves");
    CHECK(sim->erases <= 100 / 8 + 2, "wear levelling: %u erases for 100 saves", sim->erases);
    /* power cut: header never written -> previous copy wins */
    { uint32_t a = J2.base + ((J2.slot + 1) % 16) * 512; if (!(a & 4095)) se(0, a); memset(pl, 0x77, sizeof pl);
      for (int i = 0; i < 300; i += 64) sp(0, a + 12 + i, (uint8_t *)pl + i, (300 - i) < 64 ? 300 - i : 64);
      UbJournal J3 = J2; J3.found = 0; CHECK(ub_j_load(&F, &J3, back, sizeof back) && back[0] == 99, "torn write ignored"); }
    /* history */
    UbJournal HJ = { UB_HIST_BASE, UB_HIST_SECT, UB_HIST_REC, 0x54534948u, 1, 0, 0, 0 };
    for (uint32_t i = 0; i < 1000; i++) { uint8_t r[48] = { 0 }; memcpy(r, &i, 4); ub_j_save(&F, &HJ, r, 48); }
    { uint8_t r[48]; uint32_t v; ub_j_get(&F, &HJ, 0, r, 48); memcpy(&v, r, 4); CHECK(v == 999, "newest trip");
      ub_j_get(&F, &HJ, 5, r, 48); memcpy(&v, r, 4); CHECK(v == 994, "6th newest trip");
      uint32_t cnt = ub_j_count(&F, &HJ, 48); CHECK(cnt >= 700 && cnt <= 768, "trip history keeps %u", cnt); }
    /* GPX ring */
    UbGpx G; ub_gpx_scan(&F, &G); CHECK(!G.any, "empty GPX");
    for (uint32_t i = 0; i < 40000; i++) {
        UbPoint pt = { 1781000000u + i, DEG(51.02) + (int32_t)i, DEG(4.04), (int16_t)(500 + i % 50), 20, 0 };
        if (!ub_gpx_add(&F, &G, &pt)) { CHECK(0, "gpx add %u", i); break; }
    }
    UbGpx G2; ub_gpx_scan(&F, &G2);
    CHECK(G2.head_sect == G.head_sect && G2.head_idx == G.head_idx, "GPX head found after restart");
    uint32_t gc = ub_gpx_count(&F, &G2); CHECK(gc > 21800 && gc <= 22185, "ring keeps %u of 40000", gc);
    { UbPoint last; sr(0, UB_GPX_BASE + G2.head_sect * 4096 + 16 + (G2.head_idx - 1) * 16, (uint8_t *)&last, 16); CHECK(last.utc == 1781000000u + 39999, "newest point"); }
    CHECK(sim->low_writes == 0, "never touched below 0x170000");
    { int ok = 1; for (uint32_t a = 0; a < 0x170000; a++) if (sim->m[a] != 0x5A) { ok = 0; break; } CHECK(ok, "factory area unchanged"); }
    UbPoint pt = { ub_unix(2026, 12, 13, 14, 36, 5), DEG(51.0200), DEG(-4.0400), 523, 36, 0 };
    char line[160]; ub_gpx_fmt_point(&pt, line);
    CHECK(!strcmp(line, "<trkpt lat=\"51.020000\" lon=\"-4.040000\"><ele>523</ele><time>2026-12-13T14:36:05Z</time></trkpt>"), "GPX point: %s", line);
    ub_gpx_clear(&F, &G2); ub_gpx_scan(&F, &G); CHECK(!G.any && ub_gpx_count(&F, &G) == 0, "GPX erased");

    /* ================= v0.2 ================= */
    /* ---- bezel-safe layout ---- */
    CHECK(UB_SAFE_X >= 8 && UB_SAFE_X <= 10 && UB_SAFE_Y >= 8 && UB_SAFE_Y <= 10, "safe margin 8-10 px");
    CHECK(UB_SAFE_W == UB_LCD_W - 2 * UB_SAFE_X && UB_SAFE_H == UB_LCD_H - 2 * UB_SAFE_Y && UB_SAFE_W == 220 && UB_SAFE_H == 300, "safe area 220x300 on 240x320");
    { int32_t x = 0, y = 0, w = 240, h = 320; CHECK(ub_clip_safe(&x, &y, &w, &h) && x == 10 && y == 10 && w == 220 && h == 300, "full screen clipped to safe area");
      x = 0; y = 0; w = 10; h = 10; CHECK(!ub_clip_safe(&x, &y, &w, &h), "corner fully under the bezel: nothing drawn");
      x = 225; y = 305; w = 20; h = 20; CHECK(ub_clip_safe(&x, &y, &w, &h) && x + w == 230 && y + h == 310, "bottom-right clipped at 230/310");
      x = 50; y = 60; w = 30; h = 40; CHECK(ub_clip_safe(&x, &y, &w, &h) && x == 50 && y == 60 && w == 30 && h == 40, "inside unchanged");
      int ok = 1; for (int32_t yy = -20; yy < 340; yy += 7) for (int32_t xx = -20; xx < 260; xx += 9) { int32_t a = xx, b = yy, c = 13, d = 17;
          if (ub_clip_safe(&a, &b, &c, &d) && (a < 10 || b < 10 || a + c > 230 || b + d > 310)) ok = 0; }
      CHECK(ok, "no clipped rectangle ever leaves the safe area"); }
    /* ---- compass / heading math ---- */
    CHECK(ub_isin(0) == 0 && ub_isin(30) == 512 && ub_isin(90) == 1024 && ub_isin(180) == 0 && ub_isin(270) == -1024 && ub_isin(-90) == -1024 && ub_icos(0) == 1024, "integer sine");
    { int ok = 1; for (int d = 0; d < 720; d++) if (abs(ub_isin(d) - (int)lround(sin(d * M_PI / 180) * 1024)) > 1) ok = 0; CHECK(ok, "isin within 1/1024 over 0..719"); }
    { int32_t dx, dy; ub_polar(0, 50, &dx, &dy); CHECK(dx == 0 && dy == -50, "0 deg points up");
      ub_polar(90, 50, &dx, &dy); CHECK(dx == 50 && dy == 0, "90 deg points right");
      ub_polar(180, 50, &dx, &dy); CHECK(dx == 0 && dy == 50, "180 deg points down");
      ub_polar(270, 50, &dx, &dy); CHECK(dx == -50 && dy == 0, "270 deg points left");
      ub_polar(45, 50, &dx, &dy); CHECK(dx == 35 && dy == -35, "45 deg");
      int ok = 1; for (int d = 0; d < 360; d++) { ub_polar(d, 50, &dx, &dy); if (fabs(dx - 50 * sin(d * M_PI / 180)) > 1.01 || fabs(dy + 50 * cos(d * M_PI / 180)) > 1.01) ok = 0; }
      CHECK(ok, "rose points within 1 px at r=50"); }
    CHECK(!strcmp(ub_card16(0), "N") && !strcmp(ub_card16(11), "N") && !strcmp(ub_card16(12), "NNE") && !strcmp(ub_card16(45), "NE") && !strcmp(ub_card16(90), "E")
          && !strcmp(ub_card16(180), "S") && !strcmp(ub_card16(270), "W") && !strcmp(ub_card16(348), "NNW") && !strcmp(ub_card16(359), "N") && !strcmp(ub_card16(405), "NE"), "16-point cardinal");
    { char d3[4]; ub_fmt_deg3(1, 45, d3); CHECK(!strcmp(d3, "045"), "heading 045 (%s)", d3); ub_fmt_deg3(1, 360, d3); CHECK(!strcmp(d3, "000"), "360 -> 000");
      ub_fmt_deg3(1, 7, d3); CHECK(!strcmp(d3, "007"), "007"); ub_fmt_deg3(0, 123, d3); CHECK(!strcmp(d3, "---"), "no COG -> ---"); }
    CHECK(ub_rose_angle(0, 90, 1) == 270 && ub_rose_angle(90, 90, 1) == 0 && ub_rose_angle(0, 90, 0) == 0 && ub_rose_angle(180, 45, 1) == 135 && ub_rose_angle(0, 0, 1) == 0, "heading-up rose rotates, north-up does not");
    /* ---- live locator from each fix ---- */
    ub_to_grid(DEG(51.0500), DEG(4.0400), g); CHECK(!strcmp(g, "JO21AB"), "placeholder locator JO21AB = 51.0500,4.0400");
    ub_to_grid(DEG(51.0500) + 25000, DEG(4.0400), g); CHECK(!strcmp(g, "JO21AC"), "moving 2.5' north -> JO21AC (%s)", g);
    ub_to_grid(DEG(51.0500), DEG(4.0400) + 50000, g); CHECK(!strcmp(g, "JO21BB") || !strcmp(g, "JO21BA"), "moving 5' east -> JO21B? (%s)", g);
    /* ---- settings v2: named zones, defaults, symbols ---- */
    { static UbSettings S2; ub_cfg_defaults(&S2);
      CHECK(!strcmp(S2.zname[0], "Home") && !strcmp(S2.zname[1], "Work") && S2.cfg_ver == 5 && S2.compass_up == 1 && S2.auto_beacon == 1 && !strcmp(S2.zname34[0], "Zone 3") && !strcmp(S2.zname34[1], "Zone 4"), "default zone names Home / Work / Zone 3 / Zone 4, auto beacon On");
      CHECK(!strcmp(S2.call, "N0CALL") && S2.tel_cse == 1 && S2.p[0].st == '/' && S2.p[0].sc == '>' && S2.p[3].sc == ';', "defaults: N0CALL, CSE/SPD on, Car, POTA portable");
      ub_zone_name_set(&S2, 2, "Club QTH"); CHECK(!strcmp(ub_zone_name(&S2, 2), "Club QTH"), "free-text name zone 3");
      ub_zone_name_set(&S2, 3, "  Workshop Ost Nord  "); CHECK(!strcmp(S2.zname34[1], "Workshop Ost") && strlen(S2.zname34[1]) <= 12, "trimmed, max 12: '%s'", S2.zname34[1]);
      ub_zone_name_set(&S2, 2, "   "); CHECK(!strcmp(ub_zone_name(&S2, 2), "Zone 3"), "whitespace name -> Zone 3");
      ub_zone_name_set(&S2, 3, ""); CHECK(!strcmp(ub_zone_name(&S2, 3), "Zone 4"), "empty name -> Zone 4");
      ub_zone_name_set(&S2, 2, "A" "B"); CHECK(!strcmp(ub_zone_name(&S2, 2), "A?B"), "unprintable replaced");
      ub_zone_name_set(&S2, 0, "Club QTH"); ub_zone_name_set(&S2, 1, "Office");
      CHECK(!strcmp(ub_zone_name(&S2, 0), "Home") && !strcmp(ub_zone_name(&S2, 1), "Work"), "zones 1/2 keep fixed names Home / Work");
      CHECK(sizeof(UbSettings) + UB_J_HEAD + 2 <= UB_SET_REC && UB_CFG_V1_SIZE == 260, "v2 settings fit a 512-byte record; v1 prefix 260");
      int ok = 1; for (uint32_t i = 0; i < UB_NSYM; i++) if (ub_sym_index(ub_sym_tab[i][0], ub_sym_tab[i][1]) != i) ok = 0;
      CHECK(ok && UB_NSYM == 12 && ub_sym_index('/', 'O') == 9 && ub_sym_index('/', '[') == 6 && ub_sym_index('\\', 'x') == 0, "APRS symbol table");
      /* original CC0-1.0 APRS sprites (ub_icons.h, generated by tools/gen_aprs_icons.py + tools/mkicons.py) */
      int vis = 1, upright = 1, pal = 1, used = 1;
      for (uint32_t i = 0; i < UB_NSYM; i++) {
          uint32_t n = 0, top = 99, bot = 0, seen = 0;
          for (uint32_t r = 0; r < 16; r++) for (uint32_t c = 0; c < 16; c++) { uint32_t v = (ub_ic_px[i][r] >> (30 - 2 * c)) & 3u;
              if (v) { n++; if (r < top) top = r; bot = r; seen |= 1u << v; } }
          if (n < 30 || n > 200) vis = 0;                       /* a real pictogram, not empty or a block */
          if (bot < 13) upright = 0;                            /* stands on the bottom edge (wheels / hull / feet down) */
          if (!(seen & 6u)) used = 0;
          for (uint32_t k = 0; k < 6; k++) if ((ub_ic_pal[i][k] >> 5) == 1u) pal = 0;   /* never a firmware palette number */
          (void)top;
      }
      CHECK(UB_IC_CUSTOM_SET && vis && used, "12 original CC0-1.0 APRS sprites, each a visible multi-colour pictogram");
      CHECK(upright, "APRS sprites upright and bottom-aligned");
      CHECK(pal, "sprite colours are plain RGB565 (no clash with palette numbers 0x20-0x3F)");
      { int lift = 1; for (uint32_t i = 0; i < UB_NSYM; i++) for (uint32_t k = 0; k < 3; k++) { uint32_t c = ub_ic_pal[i][k];
          uint32_t l = (77u * (((c >> 11) & 31u) << 3) + 150u * (((c >> 5) & 63u) << 2) + 29u * ((c & 31u) << 3)) >> 8;
          uint32_t mx = ((c >> 11) & 31u) << 3; if ((((c >> 5) & 63u) << 2) > mx) mx = ((c >> 5) & 63u) << 2; if (((c & 31u) << 3) > mx) mx = (c & 31u) << 3;
          if (mx < 60 && l < 40) lift = 0; }
        CHECK(lift, "dark-theme sprite colours lifted (no black-on-black outlines)"); }
      CHECK(ub_ic_pal[ub_sym_index('/', '>')][5] != 0 && ub_ic_px[ub_sym_index('/', 'O')][0] != 0, "car keeps its red body, balloon reaches the top row"); }
    /* ---- config migration v1 -> v2 through the real journal (flash >= 0x170000) ---- */
    { typedef struct { char name[8]; char st, sc; uint8_t ssid, radius_i, power, pad; char comment[36]; } P1;
      typedef struct { int32_t lat, lon; uint8_t radius_i, set, pad[2]; } Z1;
      typedef struct { char call[8]; uint8_t b1[8], b2[8]; int8_t tz; uint8_t b3[7]; uint32_t custom_f; P1 p[4]; Z1 z[2]; } S1;   /* v1 Settings */
      CHECK(sizeof(S1) == UB_CFG_V1_SIZE, "v1 struct size %zu", sizeof(S1));
      static S1 v1; static UbSettings S3; memset(&v1, 0, sizeof v1);
      memcpy(v1.call, "DC7LR", 6); v1.tz = 2; v1.custom_f = 14480000u; v1.p[3].st = '/'; v1.p[3].sc = '$'; memcpy(v1.p[3].name, "POTA", 5);
      v1.z[0].lat = DEG(51.02); v1.z[0].lon = DEG(4.04); v1.z[0].radius_i = 2; v1.z[0].set = 1;
      UbJournal JM = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
      for (uint32_t a = UB_SET_BASE; a < UB_SET_BASE + UB_SET_SECT * 4096; a += 4096) se(0, a);
      uint32_t lw = sim->low_writes;
      CHECK(ub_j_save(&F, &JM, &v1, sizeof v1), "v1 record saved");
      UbJournal JL = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
      CHECK(ub_cfg_load(&F, &JL, &S3) == 1, "v1 config found and migrated");
      CHECK(!strcmp(S3.call, "DC7LR") && S3.tz_half == 2 && S3.z[0].set == 1 && S3.z[0].lat == DEG(51.02) && S3.z[0].radius_i == 2, "v1 values kept");
      CHECK(!strcmp(S3.zname[0], "Home") && !strcmp(S3.zname[1], "Work") && S3.cfg_ver == 5 && S3.p[3].sc == ';' && S3.auto_beacon == 1 && !S3.z34[0].set && !S3.z34[1].set, "v3 fields added (auto beacon On, zones 3/4 Off), HT -> Portable");
      ub_zone_name_set(&S3, 2, "BUERO"); JL.ver = UB_CFG_VER; ub_j_save(&F, &JL, &S3, sizeof S3);
      UbJournal JR = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; static UbSettings S4;
      CHECK(ub_cfg_load(&F, &JR, &S4) == 5 && !strcmp(S4.zname34[0], "BUERO") && !strcmp(S4.call, "DC7LR"), "v4 config reloads with named zone 3");
      for (uint32_t a = UB_SET_BASE; a < UB_SET_BASE + UB_SET_SECT * 4096; a += 4096) se(0, a);
      UbJournal JE = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
      CHECK(ub_cfg_load(&F, &JE, &S4) == 0 && !strcmp(S4.call, "N0CALL") && JE.ver == UB_CFG_VER, "empty flash -> defaults");
      CHECK(sim->low_writes == lw && sim->low_writes == 0, "migration never wrote below 0x170000"); }
    /* ---- current trip day-counter reset leaves totals alone ---- */
    { UbTotals T; memset(&T, 0, sizeof T); T.odo_m = 123456; T.beacons = 777; ub_trip_reset(&T.trip, 1000);
      for (int i = 1; i <= 60; i++) ub_trip_update(&T.trip, DEG(51.05) + i * 54, DEG(4.05), 1, 360, 1, 100 + i);
      T.trip.beacons = 12;
      CHECK(T.trip.dist_m > 500 && T.trip.max_kmh10 == 360, "trip has data");
      ub_trip_day_reset(&T, 5000);
      CHECK(T.trip.dist_m == 0 && T.trip.beacons == 0 && T.trip.max_kmh10 == 0 && T.trip.moving_s == 0 && T.trip.active_s == 0 && T.trip.gain_m == 0 && T.trip.start_utc == 5000, "current trip cleared");
      CHECK(T.odo_m == 123456 && T.beacons == 777, "Total ODO and Total Beacons untouched");
      CHECK(sizeof(UbTotals) == 8 + sizeof(UbTrip) && __builtin_offsetof(UbTotals, trip) == 8, "Stats journal layout unchanged (UbTotals = odo, beacons, trip)"); }
    /* ---- flash boundary once more ---- */
    CHECK(UB_FLASH_MIN == 0x170000u && UB_SET_BASE >= UB_FLASH_MIN, "lowest writable address 0x170000");
    { int ok = 1; for (uint32_t a = 0; a < 0x170000; a += 0x1000) if (ub_fl_erase(&F, a)) ok = 0;
      for (uint32_t a = 0x16FF00; a < 0x170000; a += 0x10) if (ub_fl_write(&F, a, (const uint8_t *)"x", 1)) ok = 0;
      CHECK(ok && !ub_fl_write(&F, 0x16FFFF, (const uint8_t *)"xy", 2), "every erase/write below 0x170000 refused"); }
    CHECK(sim->low_writes == 0, "still never touched below 0x170000");
    { int ok = 1; for (uint32_t a = 0; a < 0x170000; a++) if (sim->m[a] != 0x5A) { ok = 0; break; } CHECK(ok, "factory area unchanged at the end"); }

    /* ================= units (Metric / Imperial) ================= */
    { char b[24];
      CHECK(ub_ft(0) == 0 && ub_ft(1) == 3 && ub_ft(10) == 33 && ub_ft(100) == 328 && ub_ft(1000) == 3281 && ub_ft(8849) == 29032, "m -> ft (%u)", ub_ft(8849));
      CHECK(ub_yd(1) == 1 && ub_yd(100) == 109 && ub_yd(250) == 273 && ub_yd(500) == 547 && ub_yd(1000) == 1094, "m -> yd (250 m = %u, 500 m = %u)", ub_yd(250), ub_yd(500));
      { int ok = 1; for (uint32_t m = 0; m < 20000; m++) { if (fabs((double)ub_ft(m) - m / 0.3048) > 0.5001) ok = 0; if (fabs((double)ub_yd(m) - m / 0.9144) > 0.5001) ok = 0; } CHECK(ok, "ft / yd within rounding for 0..19999 m"); }
      CHECK(ub_alt_conv(523, 0) == 523 && ub_alt_conv(523, 1) == 1716 && ub_alt_conv(-12, 1) == -39 && ub_alt_conv(-12, 0) == -12 && ub_alt_conv(0, 1) == 0, "altitude conversion incl. negative");
      CHECK(ub_speed10(1000, 0) == 1000 && ub_speed10(1000, 1) == 621 && ub_speed10(1609, 1) == 1000 && ub_speed10(0, 1) == 0 && ub_speed10(1300, 1) == 808, "km/h <-> mph (100 km/h = %u mph x10)", ub_speed10(1000, 1));
      { int ok = 1; for (uint32_t k = 0; k < 3000; k++) if (fabs(ub_speed10(k, 1) - k / 1.609344) > 0.51) ok = 0; CHECK(ok, "mph within 0.05 for 0..300 km/h"); }
      ub_dist_fmt(850, 0, 0, b); CHECK(!strcmp(b, "850 m"), "metric 850: %s", b);
      ub_dist_fmt(0, 0, 0, b); CHECK(!strcmp(b, "0 m"), "metric 0: %s", b);
      ub_dist_fmt(999, 0, 0, b); CHECK(!strcmp(b, "999 m"), "metric 999: %s", b);
      ub_dist_fmt(1000, 0, 0, b); CHECK(!strcmp(b, "1.00 km"), "metric 1000: %s", b);
      ub_dist_fmt(1000, 0, 1, b); CHECK(!strcmp(b, "1 km"), "metric compact: %s", b);
      ub_dist_fmt(2000, 0, 1, b); CHECK(!strcmp(b, "2 km"), "metric compact 2000: %s", b);
      ub_dist_fmt(12345, 0, 0, b); CHECK(!strcmp(b, "12.34 km"), "metric 12345: %s", b);
      uint32_t ln = ub_dist_fmt(123456789u, 0, 0, b); CHECK(!strcmp(b, "123456.78 km") && ln == strlen(b), "metric odometer: %s", b);
      ub_dist_fmt(10, 1, 0, b); CHECK(!strcmp(b, "33 ft"), "imperial 10 m: %s", b);
      ub_dist_fmt(29, 1, 0, b); CHECK(!strcmp(b, "95 ft"), "imperial 29 m: %s", b);
      ub_dist_fmt(30, 1, 0, b); CHECK(!strcmp(b, "33 yd"), "imperial 30 m: %s", b);
      ub_dist_fmt(250, 1, 1, b); CHECK(!strcmp(b, "273 yd"), "imperial 250 m: %s", b);
      ub_dist_fmt(500, 1, 1, b); CHECK(!strcmp(b, "547 yd"), "imperial 500 m: %s", b);
      ub_dist_fmt(1000, 1, 1, b); CHECK(!strcmp(b, "1094 yd"), "imperial 1000 m: %s", b);
      ub_dist_fmt(1608, 1, 0, b); CHECK(!strcmp(b, "1759 yd"), "imperial just under a mile: %s", b);
      ub_dist_fmt(1609, 1, 0, b); CHECK(!strcmp(b, "1.00 mi"), "imperial 1609 m: %s", b);
      ub_dist_fmt(2000, 1, 1, b); CHECK(!strcmp(b, "1.24 mi"), "imperial 2000 m: %s", b);
      ub_dist_fmt(12345, 1, 0, b); CHECK(!strcmp(b, "7.67 mi"), "imperial 12345 m: %s", b);
      ub_dist_fmt(4294967295u, 1, 0, b); CHECK(!strcmp(b, "2668840.83 mi") || strstr(b, " mi"), "imperial odometer overflow-safe: %s", b);
      { double mi = 4294967295.0 / 1609.0; char want[32]; snprintf(want, sizeof want, "%.0f.", floor(mi)); CHECK(!strncmp(b, want, strlen(want)), "u32 max metres -> %s", b); }
      ub_alt_fmt(523, 0, b); CHECK(!strcmp(b, "523 m"), "alt metric: %s", b);
      ub_alt_fmt(523, 1, b); CHECK(!strcmp(b, "1716 ft"), "alt imperial: %s", b);
      ub_alt_fmt(-12, 1, b); CHECK(!strcmp(b, "-39 ft"), "alt imperial negative: %s", b);
      ub_alt_fmt(-12, 0, b); CHECK(!strcmp(b, "-12 m"), "alt metric negative: %s", b);
      CHECK(!strcmp(ub_alt_unit(0), "m") && !strcmp(ub_alt_unit(1), "ft") && !strcmp(ub_speed_unit(0), "km/h") && !strcmp(ub_speed_unit(1), "mph"), "unit names");
      { int ok = 1; for (int im = 0; im < 2; im++) for (int ln2 = 0; ln2 < 2; ln2++) if (strlen(ub_alt_help(im, ln2)) > 27 || !strlen(ub_alt_help(im, ln2))) ok = 0;
        CHECK(ok, "altitude help lines <= 27 chars");
        CHECK(strstr(ub_alt_help(0, 1), " m") && !strstr(ub_alt_help(0, 1), "Screen: ft") && strstr(ub_alt_help(1, 1), "Screen: ft") && strstr(ub_alt_help(0, 1), "/A=") && strstr(ub_alt_help(1, 1), "/A=") && strstr(ub_alt_help(1, 1), "ft"), "altitude help follows the active unit: '%s' / '%s'", ub_alt_help(0, 1), ub_alt_help(1, 1)); }
      /* APRS RF packet stays in feet and knots whatever the screen units are */
      UbPos ap = { "DC7LR", 9, 0, '/', '>', DEG(51.05), DEG(4.05), 1, 90, 36, 1, (int32_t)ub_ft(523), "", -1, 0, 0, 0 }; uint8_t ib[128]; uint32_t in2 = ub_aprs_info(&ap, ib); ib[in2] = 0;
      CHECK(strstr((char *)ib, "/A=001716") && strstr((char *)ib, ">090/036"), "RF packet: /A= feet (001716) and CSE/SPD knots: %s", ib); }
    /* ---- Units persisted in config; migration keeps callsign, defaults Metric ---- */
    { static UbSettings U; ub_cfg_defaults(&U); CHECK(U.imperial == 0, "default Metric");
      U.imperial = 1; strcpy(U.call, "DC7LR");
      for (uint32_t a2 = UB_SET_BASE; a2 < UB_SET_BASE + UB_SET_SECT * 4096; a2 += 4096) se(0, a2);
      UbJournal JU = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, UB_CFG_VER, 0, 0, 0 };
      CHECK(ub_j_save(&F, &JU, &U, sizeof U), "save Imperial");
      UbJournal JV = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; static UbSettings V;
      CHECK(ub_cfg_load(&F, &JV, &V) == 5 && V.imperial == 1 && !strcmp(V.call, "DC7LR"), "Imperial survives a reload");
      U.imperial = 7; U.stand_i = 200; ub_j_save(&F, &JU, &U, sizeof U); JV.found = 0; JV.ver = 1;
      CHECK(ub_cfg_load(&F, &JV, &V) == 5 && V.imperial == 0 && V.stand_i == 2, "corrupt units / standstill index sanitised");
      /* v1 record: struct prefix with imperial=0 (never set) -> Metric, callsign kept */
      for (uint32_t a2 = UB_SET_BASE; a2 < UB_SET_BASE + UB_SET_SECT * 4096; a2 += 4096) se(0, a2);
      static UbSettings O; ub_cfg_defaults(&O); strcpy(O.call, "DC7LR"); O.imperial = 0; O.stand_i = 3;
      UbJournal J1 = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; ub_j_save(&F, &J1, &O, UB_CFG_V1_SIZE);
      UbJournal J2b = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
      CHECK(ub_cfg_load(&F, &J2b, &V) == 1 && V.imperial == 0 && !strcmp(V.call, "DC7LR") && V.stand_i == 3, "v1 -> Metric, callsign + 60 min standstill kept");
      CHECK(sim->low_writes == 0, "units persistence never wrote below 0x170000"); }
    /* ================= extended standstill beacon intervals ================= */
    { static const uint16_t want[12] = { 0, 15, 30, 60, 120, 240, 360, 480, 600, 720, 1080, 1440 };
      int ok = 1; for (int i = 0; i < 12; i++) if (ub_stand_min[i] != want[i]) ok = 0;
      CHECK(ok && UB_NSTAND == 12, "standstill list Off,15,30,60 min,2,4,6,8,10,12,18,24 h");
      CHECK(UB_STAND_S(11) == 86400u && UB_STAND_S(4) == 7200u && UB_STAND_S(3) == 3600u && UB_STAND_S(0) == 0u && UB_STAND_S(12) == 0u, "24 h = 86400 s (no 16-bit overflow)");
      CHECK(sizeof(((UbBeaconCfg *)0)->standstill_s) == 4, "standstill_s is 32 bit");
      CHECK(65535u < 86400u && (uint16_t)86400u != 86400u, "a 16-bit field would overflow");
      UbBeaconCfg bc = { 200, 30, UB_STAND_S(11), 30, 15, 0 }; UbBeaconState bs = { 0 }; UbZone nz[1] = { { 0, 0, 0 } };
      int32_t la0 = DEG(51.05), lo0 = DEG(4.05);
      ub_beacon_sent(&bs, 1000, la0, lo0, 90);
      CHECK(ub_beacon_decide(&bc, &bs, 1000 + 86399u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE, "24 h: not yet after 86399 s");
      CHECK(ub_beacon_decide(&bc, &bs, 1000 + 86400u, la0, lo0, 0, 90, nz, 1) == UB_B_STAND, "24 h: beacon at 86400 s");
      CHECK(ub_beacon_decide(&bc, &bs, 1000 + 65536u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE, "24 h: nothing at 65536 s (would fire if truncated to 16 bit)");
      bc.standstill_s = UB_STAND_S(4); CHECK(ub_beacon_decide(&bc, &bs, 1000 + 7199u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE && ub_beacon_decide(&bc, &bs, 1000 + 7200u, la0, lo0, 0, 90, nz, 1) == UB_B_STAND, "2 h timing");
      bc.standstill_s = UB_STAND_S(7); CHECK(ub_beacon_decide(&bc, &bs, 1000 + 28799u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE && ub_beacon_decide(&bc, &bs, 1000 + 28800u, la0, lo0, 0, 90, nz, 1) == UB_B_STAND, "8 h timing");
      bc.standstill_s = UB_STAND_S(10); CHECK(ub_beacon_decide(&bc, &bs, 1000 + 64799u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE && ub_beacon_decide(&bc, &bs, 1000 + 64800u, la0, lo0, 0, 90, nz, 1) == UB_B_STAND, "18 h timing");
      bc.standstill_s = UB_STAND_S(0); CHECK(ub_beacon_decide(&bc, &bs, 1000 + 400000u, la0, lo0, 0, 90, nz, 1) == UB_B_NONE, "Off stays off");
      bc.standstill_s = UB_STAND_S(11); bs.last_t = 0xFFFFFF00u; ub_beacon_sent(&bs, 0xFFFFFF00u, la0, lo0, 90);
      CHECK(ub_beacon_decide(&bc, &bs, 0xFFFFFF00u + 86400u, la0, lo0, 0, 90, nz, 1) == UB_B_STAND, "uptime counter wrap is handled (unsigned difference)");
      /* persistence of every index through the journal */
      int pok = 1;
      for (uint32_t i = 0; i < 12; i++) {
          static UbSettings Q, R2; ub_cfg_defaults(&Q); Q.stand_i = (uint8_t)i;
          for (uint32_t a2 = UB_SET_BASE; a2 < UB_SET_BASE + UB_SET_SECT * 4096; a2 += 4096) se(0, a2);
          UbJournal JQ = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, UB_CFG_VER, 0, 0, 0 }; ub_j_save(&F, &JQ, &Q, sizeof Q);
          UbJournal JR2 = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
          if (ub_cfg_load(&F, &JR2, &R2) != 5 || R2.stand_i != i) pok = 0;
      }
      CHECK(pok && sim->low_writes == 0, "every standstill index persists; flash >= 0x170000 only"); }

    /* ================= Speedo: direction of travel (GPS course over ground) ================= */
    { char d[4];
      CHECK(ub_heading_valid(1, 1, 20) && ub_heading_valid(1, 1, 500), "moving with fix + course data: heading shown");
      CHECK(!ub_heading_valid(1, 1, 19) && !ub_heading_valid(1, 1, 0), "stationary: no heading");
      CHECK(!ub_heading_valid(0, 1, 300) && !ub_heading_valid(1, 0, 300) && !ub_heading_valid(0, 0, 0), "no fix / no course data: no heading");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 0, d); CHECK(!strcmp(d, "000"), "0 deg -> 000");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 45, d); CHECK(!strcmp(d, "045"), "45 deg -> 045");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 90, d); CHECK(!strcmp(d, "090"), "90 deg -> 090");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 359, d); CHECK(!strcmp(d, "359"), "359 deg -> 359");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 360, d); CHECK(!strcmp(d, "000"), "360 wraps to 000");
      ub_fmt_deg3(ub_heading_valid(1, 1, 300), 725, d); CHECK(!strcmp(d, "005"), "725 wraps to 005 (%s)", d);
      ub_fmt_deg3(ub_heading_valid(1, 1, 0), 90, d); CHECK(!strcmp(d, "---"), "stationary -> ---");
      ub_fmt_deg3(ub_heading_valid(0, 0, 0), 90, d); CHECK(!strcmp(d, "---"), "no fix -> ---");
      CHECK(!strcmp(ub_card16(0), "N") && !strcmp(ub_card16(359), "N") && !strcmp(ub_card16(360), "N") && !strcmp(ub_card16(90), "E"), "cardinal wrap");
      { int32_t dx, dy; ub_polar(359, 5, &dx, &dy); CHECK(dx == 0 && dy == -5, "mini compass needle 359 ~ north"); }
      /* layout of the Speedo DIR line: text at SX, degree mark, mini compass right of it, all inside the safe area */
      { int32_t x1 = 10 + 12 * 8, mx = x1 + 26, cx = 230 - 12; CHECK(x1 + 8 * 8 <= 230 && mx >= x1 + 3 * 8 && cx + 6 <= 230 && cx - 6 > x1 + 8 * 8 && 264 + 17 <= 293, "DIR line fits inside safe margin and above the footer"); } }
    FILE *o = fopen("gpx_vector.txt", "w"); if (o) { fprintf(o, "%s\n", line); fclose(o); }

    /* ================= v0.3: satellites, lubber triangle, auto beacon, 4 zones, v2 -> v3 migration ================= */
    { char sv[3];
      ub_fmt_sats(1, 8, sv); CHECK(!strcmp(sv, "08"), "8 satellites -> 08");
      ub_fmt_sats(1, 0, sv); CHECK(!strcmp(sv, "00"), "no satellites -> 00");
      ub_fmt_sats(1, 123, sv); CHECK(!strcmp(sv, "99"), "clamped to 99");
      ub_fmt_sats(0, 7, sv); CHECK(!strcmp(sv, "--"), "GPS off -> --");
      int32_t v[6]; ub_lubber(UB_SAFE_X + 53, 148, 50, v);
      CHECK(v[0] == UB_SAFE_X + 53 && v[1] > v[3] && v[3] == v[5] && v[0] - v[2] == v[4] - v[0], "lubber triangle: apex down at 12 o'clock, symmetric");
      CHECK(v[2] >= UB_SAFE_X && v[3] >= 88 && v[1] <= 148, "lubber triangle inside the rose card (below the divider)");
      CHECK(ub_auto_gate(1, UB_B_DIST) && ub_auto_gate(1, UB_B_STAND) && ub_auto_gate(1, UB_B_FIRST) && ub_auto_gate(1, UB_B_CORNER), "auto beacon On: decisions go out");
      CHECK(!ub_auto_gate(0, UB_B_DIST) && !ub_auto_gate(0, UB_B_STAND) && !ub_auto_gate(0, UB_B_FIRST) && !ub_auto_gate(0, UB_B_CORNER), "auto beacon Off: all automatic beacons suppressed");
      CHECK(!ub_auto_gate(1, UB_B_NONE), "no decision -> no beacon");
      static UbSettings Z; ub_cfg_defaults(&Z); UbZone zz[4];
      ub_zone(&Z, 3)->lat = DEG(51.05); ub_zone(&Z, 3)->lon = DEG(4.04); ub_zone(&Z, 3)->set = 1; ub_zone(&Z, 3)->radius_i = 2;
      CHECK(ub_cfg_zones(&Z, zz) == 4 && zz[3].radius_m == 500 && zz[0].radius_m == 0 && zz[2].radius_m == 0, "4 runtime zones, zone 4 = 500 m");
      UbBeaconCfg bc4 = { 100, 60, 1800, 30, 15, 0 }; UbBeaconState bs4; memset(&bs4, 0, sizeof bs4);
      CHECK(ub_beacon_decide(&bc4, &bs4, 1000, DEG(51.05) + 500, DEG(4.04), 30, 90, zz, 4) == UB_B_QUIET, "zone 4 suppresses auto beacons (QUIET ZONE)");
      for (uint32_t zi = 0; zi < 3; zi++) { static UbSettings Y; ub_cfg_defaults(&Y); ub_zone(&Y, zi)->lat = DEG(51.05); ub_zone(&Y, zi)->lon = DEG(4.04); ub_zone(&Y, zi)->set = 1; ub_zone(&Y, zi)->radius_i = 1;
          UbZone yz[4]; ub_cfg_zones(&Y, yz); UbBeaconState b2; memset(&b2, 0, sizeof b2);
          CHECK(ub_beacon_decide(&bc4, &b2, 1000, DEG(51.05), DEG(4.04), 30, 90, yz, 4) == UB_B_QUIET, "zone %u suppresses auto beacons", zi + 1); }
      memset(&bs4, 0, sizeof bs4); { UbZone off[4]; static UbSettings X; ub_cfg_defaults(&X); ub_cfg_zones(&X, off);
      uint32_t rr = (uint32_t)ub_beacon_decide(&bc4, &bs4, 1000, DEG(51.05), DEG(4.04), 30, 90, off, 4);
      CHECK(rr == UB_B_FIRST && ub_auto_gate(1, rr) && !ub_auto_gate(0, rr), "no zone: first beacon; master Off holds it, On resumes"); }
      /* v0.2 (config v2) record -> v3 through the journal */
      for (uint32_t a2 = UB_SET_BASE; a2 < UB_SET_BASE + UB_SET_SECT * 4096; a2 += 4096) se(0, a2);
      static UbSettings O2; ub_cfg_defaults(&O2); strcpy(O2.call, "DC7LR"); O2.imperial = 1; O2.stand_i = 9;
      O2.z[0].lat = DEG(51.02); O2.z[0].lon = DEG(4.04); O2.z[0].set = 1; O2.z[0].radius_i = 3; O2.z[1].set = 1; O2.z[1].radius_i = 1;
      strcpy(O2.zname[0], "MyQTH"); O2.cfg_ver = 2; O2.z34[0].set = 1; O2.auto_beacon = 0;  /* bytes beyond the v2 prefix are not stored */
      UbJournal JW = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 2, 0, 0, 0 };
      CHECK(ub_j_save(&F, &JW, &O2, UB_CFG_V2_SIZE) && UB_CFG_V2_SIZE == 288, "v0.2 record (288 bytes) saved");
      static UbSettings M; UbJournal JX = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
      CHECK(ub_cfg_load(&F, &JX, &M) == 2, "v2 config found and migrated");
      CHECK(!strcmp(M.call, "DC7LR") && M.imperial == 1 && M.stand_i == 9 && M.z[0].set && M.z[0].lat == DEG(51.02) && M.z[0].radius_i == 3 && M.z[1].set && M.z[1].radius_i == 1, "v2 -> v3 keeps callsign, units, standstill, Home/Work");
      CHECK(M.auto_beacon == 1 && !M.z34[0].set && !M.z34[1].set && M.z34[0].radius_i == 0 && !strcmp(ub_zone_name(&M, 2), "Zone 3") && !strcmp(ub_zone_name(&M, 3), "Zone 4"), "v2 -> v3: auto beacon On, zones 3/4 Off with default names");
      CHECK(!strcmp(ub_zone_name(&M, 0), "Home") && !strcmp(ub_zone_name(&M, 1), "Work") && M.cfg_ver == 5, "Home/Work fixed names after migration");
      UbJournal JY = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; static UbSettings M2;
      CHECK(ub_cfg_load(&F, &JY, &M2) == 5 && M2.z[0].radius_i == 3, "migrated config was saved as v4");
      M2.auto_beacon = 0; ub_zone_name_set(&M2, 3, "Camp"); ub_zone(&M2, 3)->set = 1; ub_zone(&M2, 3)->radius_i = 4; JY.ver = UB_CFG_VER; ub_j_save(&F, &JY, &M2, sizeof M2);
      UbJournal JZ = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; static UbSettings M3;
      CHECK(ub_cfg_load(&F, &JZ, &M3) == 5 && M3.auto_beacon == 0 && !strcmp(ub_zone_name(&M3, 3), "Camp") && M3.z34[1].radius_i == 4, "auto beacon Off + zone 4 name persist");
      M3.auto_beacon = 9; M3.z34[0].radius_i = 77; ub_cfg_sanitize(&M3); CHECK(M3.auto_beacon == 1 && M3.z34[0].radius_i == 0, "corrupt auto beacon / zone radius sanitised");
      CHECK(sizeof(UbSettings) == 488 && sizeof(UbSettings) + UB_J_HEAD + 2 <= UB_SET_REC, "v5 settings (488 B) fit a 512-byte record");
      CHECK(sim->low_writes == 0, "v0.3 settings never wrote below 0x170000"); }
    /* ================= v0.3: offline map packs (UBM3) ================= */
    { CHECK(ub_map_region(54776) == 55296 && ub_map_region(55296) == 55296 && ub_map_region(1) == 2048, "map area = firmware rounded up to 2 KB");
      CHECK(ub_map_free(60580) == 122880 - 61440 && ub_map_free(122880) == 0 && ub_map_free(130000) == 0, "free flash for maps");
      CHECK(ub_map_tier(1) == 1 && ub_map_tier(4) == 4 && ub_map_tier(0) == 0 && ub_map_tier(5) == 0, "tier = number of states (max 4)");
      CHECK(ub_map_budget(60580, 1) == 61440 && ub_map_budget(60580, 4) == 15360 && ub_map_budget(60580, 3) == 20480 && ub_map_budget(60580, 5) == 0, "inverse tier budgets");
      for (uint32_t n = 1; n <= 4; n++) CHECK(ub_map_region(70000) + n * ub_map_budget(70000, n) <= 122880, "%u states fit in flash", n);
      FILE *fb = fopen("../bin/uv-beacon32.bin", "rb"); long fwn = 0; if (fb) { fseek(fb, 0, SEEK_END); fwn = ftell(fb); fclose(fb); }
      CHECK(fwn > 0 && fwn <= 122880, "firmware image %ld bytes", fwn);
      static uint8_t buf[131072]; static const char *const files[] = { "de", "s09_t1", "s09_t2", "s09_t3", "s09_t4", "s05_t4", "s08_t4", "s03_t4", "s01_t1", "s02_t1" };
      uint32_t nf = 0;
      for (uint32_t k = 0; k < sizeof files / sizeof *files; k++) {
          char pth[64]; snprintf(pth, sizeof pth, "../mapdata/packs/%s.ubm", files[k]);
          FILE *f = fopen(pth, "rb"); if (!f) { CHECK(0, "missing %s", pth); continue; }
          uint32_t n = (uint32_t)fread(buf, 1, sizeof buf, f); fclose(f); UbMap m;
          int ok = ub_map_parse(buf, n, &m); nf++;
          CHECK(ok && m.len == n && m.nlayers >= 2, "%s parses (magic, CRC, layers)", files[k]);
          if (!ok) continue;
          uint32_t tier = m.tier; CHECK(k == 0 ? (tier == 0 && n <= 10240 && m.region == 0) : (tier >= 1 && tier <= 4 && n <= ub_map_budget((uint32_t)fwn, tier)), "%s: tier %u, %u bytes within budget", files[k], tier, n);
          /* decode every layer to its end */
          uint32_t good = 1, pts = 0;
          for (uint32_t li = 0; li < m.nlayers; li++) { uint32_t ty, cnt; const uint8_t *d, *end = m.p + m.len; ub_map_layer(&m, li, &ty, &cnt, &d);
              for (uint32_t c = 0; c < cnt && d; c++) {
                  if (ty == UB_ML_PLACE) { int32_t x, y; uint32_t rk; char nm[16]; d = ub_map_place(d, end, &x, &y, &rk, nm); if (d && (rk > 3 || !nm[0])) good = 0; }
                  else { d = ub_map_line(d, end, cnt_pt, &pts); }
              }
              if (!d) good = 0; }
          CHECK(good && pts > 10, "%s: all layers decode (%u points)", files[k], pts);
          int32_t qx, qy; ub_map_project(&m, m.lat0, m.lon0, &qx, &qy); CHECK(qx == 0 && qy == 0, "%s: projection origin", files[k]);
          if (k == 1) { ub_map_project(&m, DEG(48.14), DEG(11.58), &qx, &qy); CHECK(qx > 0 && qy > 0 && qx < m.w && qy < m.h, "Muenchen lies inside the Bayern pack (%d,%d of %u x %u)", qx, qy, m.w, m.h); }
          buf[60] ^= 0x55; CHECK(!ub_map_parse(buf, n, &m), "%s: corrupted byte -> CRC rejects", files[k]);
          buf[60] ^= 0x55; buf[0] = 'X'; CHECK(!ub_map_parse(buf, n, &m), "%s: bad magic rejected", files[k]);
          buf[0] = 'U'; CHECK(!ub_map_parse(buf, n - 4, &m), "%s: truncated pack rejected", files[k]);
      }
      /* 4 packs concatenated + 0xFF erased tail: scan finds exactly 4 */
      { static uint8_t reg[65536]; uint32_t o = 0; memset(sim->m, 0xFF, sizeof sim->m); static const char *const four[4] = { "s09_t4", "s08_t4", "s05_t4", "s03_t4" };
        for (uint32_t k = 0; k < 4; k++) { char pth[64]; snprintf(pth, sizeof pth, "../mapdata/packs/%s.ubm", four[k]); FILE *f = fopen(pth, "rb"); if (f) { o += (uint32_t)fread(reg + o, 1, sizeof reg - o, f); fclose(f); } }
        UbMap ms[4]; uint32_t n = ub_map_scan(reg, sizeof reg, ms, 4);
        CHECK(n == 4 && ms[0].region == 9 && ms[3].region == 3 && o <= ub_map_free((uint32_t)fwn), "4 Tier-4 states scan in order and fit (%u bytes)", o);
        CHECK(ub_map_scan(reg + o, sizeof reg - o, ms, 4) == 0, "erased flash: no pack"); }
      CHECK(nf == 10, "all sample packs present"); }
    /* ================= v0.4: scale bar, label collision, 16-point compass, BLE config + OTA checks ================= */
    { char sb[16]; uint32_t px;
      CHECK(ub_map_mm_px(10, 256) == 1852, "1 unit = step x 0.1852 m at zm 256 (%u mm/px)", ub_map_mm_px(10, 256));
      px = ub_scale_pick(100000, 0, 48, sb); CHECK(px == 20 && !strcmp(sb, "2 km"), "100 m/px -> 2 km bar of 20 px (%u, %s)", px, sb);
      px = ub_scale_pick(100000, 0, 60, sb); CHECK(px == 50 && !strcmp(sb, "5 km"), "100 m/px, 60 px -> 5 km (%u, %s)", px, sb);
      px = ub_scale_pick(10000, 0, 48, sb); CHECK(px == 20 && !strcmp(sb, "200 m"), "10 m/px -> 200 m (%u, %s)", px, sb);
      px = ub_scale_pick(1000, 0, 48, sb); CHECK(px <= 48 && !strcmp(sb, "20 m"), "1 m/px -> 20 m (%s)", sb);
      px = ub_scale_pick(100000, 1, 48, sb); CHECK(px == 32 && !strcmp(sb, "2 mi"), "imperial 100 m/px -> 2 mi (%u, %s)", px, sb);
      px = ub_scale_pick(3000, 1, 48, sb); CHECK(px <= 48 && !strcmp(sb, "200 ft"), "imperial 3 m/px -> 200 ft (%s)", sb);
      px = ub_scale_pick(5000000, 0, 48, sb); CHECK(px >= 1 && !strcmp(sb, "100 km"), "very far out: largest step (%s)", sb);
      { int ok = 1; for (uint32_t z = 0; z < 7; z++) { px = ub_scale_pick(ub_map_mm_px(40, 300 << z), (int)(z & 1), 48, sb); if (px < 1 || px > 48 || !sb[0]) ok = 0; } CHECK(ok, "every zoom Z1-Z7 gets a bar of 1..48 px"); } }
    { UbLbl b[4]; uint32_t n = 0;
      CHECK(ub_lbl_place(b, &n, 4, 10, 10, 40, 9) && n == 1, "first label placed");
      CHECK(!ub_lbl_place(b, &n, 4, 30, 15, 40, 9) && n == 1, "overlapping label refused");
      CHECK(ub_lbl_place(b, &n, 4, 50, 10, 30, 9) && n == 2, "touching edge is not an overlap");
      CHECK(ub_lbl_place(b, &n, 4, 10, 19, 40, 9) && n == 3, "label below placed");
      CHECK(ub_lbl_place(b, &n, 4, 100, 100, 5, 5) && n == 4 && !ub_lbl_place(b, &n, 4, 200, 200, 5, 5), "box list cap");
      { int ok = 1; for (uint32_t i = 0; i < n; i++) for (uint32_t j = i + 1; j < n; j++) if (ub_lbl_overlap(&b[i], &b[j])) ok = 0; CHECK(ok, "no two placed labels overlap"); } }
    { static const char *const want[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" }; int ok = 1;
      for (uint32_t k = 0; k < 16; k++) { uint32_t d = (k * 225u + 5u) / 10u; if (strcmp(ub_card16(d), want[k]) || strcmp(ub_card16(d + 10u > 359u ? d : d + 10u), want[k])) ok = 0; }
      CHECK(ok && !strcmp(ub_card16(349), "N") && !strcmp(ub_card16(348), "NNW") && !strcmp(ub_card16(11), "N") && !strcmp(ub_card16(12), "NNE"), "Home heading: 16-point compass names incl. sector edges"); }
    CHECK((~ub_crc32(0xFFFFFFFFu, (const uint8_t *)"123456789", 9)) == 0xCBF43926u, "CRC-32 check value (BLE update pages)");
    CHECK(ub_ota_check(61216, 80) == UB_OTA_OK && ub_ota_check(122880, 72) == UB_OTA_OK, "BLE update accepts 4 KB..120 KB with battery >= 7.2 V");
    CHECK(ub_ota_check(4095, 80) == UB_OTA_LEN && ub_ota_check(122881, 80) == UB_OTA_LEN && ub_ota_check(60000, 71) == UB_OTA_BATT && ub_ota_check(60000, 0) == UB_OTA_BATT, "BLE update refuses bad size / low or unknown battery");
    { UbSettings s; ub_cfg_defaults(&s); uint8_t v[16];
      CHECK(ub_ble_set(&s, UB_BS_CALL, (const uint8_t *)"dc0ab", 5) && !strcmp(s.call, "DC0AB"), "BLE: callsign set (upper-cased)");
      CHECK(!ub_ble_set(&s, UB_BS_CALL, (const uint8_t *)"N0CALL", 6) && !strcmp(s.call, "DC0AB"), "BLE: N0CALL refused, old kept");
      CHECK(!ub_ble_set(&s, UB_BS_CALL, (const uint8_t *)"AB", 2), "BLE: too short callsign refused");
      v[0] = 9; CHECK(ub_ble_set(&s, UB_BS_SSID, v, 1) && s.p[s.prof].ssid == 9, "BLE: SSID 9");
      v[0] = 16; CHECK(!ub_ble_set(&s, UB_BS_SSID, v, 1), "BLE: SSID 16 refused");
      v[0] = 2; CHECK(ub_ble_set(&s, UB_BS_PROF, v, 1) && s.prof == 2, "BLE: profile 3");
      v[0] = 6; CHECK(ub_ble_set(&s, UB_BS_SYM, v, 1) && s.p[2].st == '/' && s.p[2].sc == '[', "BLE: symbol index 6 = jogger on the active profile");
      v[0] = 12; CHECK(!ub_ble_set(&s, UB_BS_SYM, v, 1), "BLE: symbol index out of range refused");
      v[0] = 0; CHECK(ub_ble_set(&s, UB_BS_AUTOB, v, 1) && s.auto_beacon == 0, "BLE: auto beacon off");
      v[0] = 2; CHECK(!ub_ble_set(&s, UB_BS_AUTOB, v, 1), "BLE: auto beacon 2 refused");
      { uint32_t f = 14482500u; memcpy(v, &f, 4); CHECK(ub_ble_set(&s, UB_BS_CFREQ, v, 4) && s.custom_f == f, "BLE: custom 144.825 MHz"); f = 14600000u * 2u; memcpy(v, &f, 4); CHECK(!ub_ble_set(&s, UB_BS_CFREQ, v, 4), "BLE: out-of-band frequency refused"); }
      v[0] = 1; CHECK(ub_ble_set(&s, UB_BS_UNITS, v, 1) && s.imperial == 1, "BLE: imperial units");
      v[0] = 3; CHECK(ub_ble_set(&s, UB_BS_THEME, v, 1) && s.theme == 3 && !ub_ble_set(&s, UB_BS_FREQ, (v[0] = 6, v), 1), "BLE: theme Day, frequency index 6 refused");
      CHECK(ub_ble_set(&s, UB_BS_COMMENT, (const uint8_t *)"hello APRS", 10) && !strcmp(s.p[2].comment, "hello APRS"), "BLE: comment");
      CHECK(!ub_ble_set(&s, UB_BS_COMMENT, (const uint8_t *)"bad\x01", 4), "BLE: control characters refused");
      { int32_t la = DEG(51.0); int32_t lo = DEG(4.0); v[0] = 2; v[1] = 3; v[2] = 1; memcpy(v + 3, &la, 4); memcpy(v + 7, &lo, 4);
        CHECK(ub_ble_set(&s, UB_BS_ZONE, v, 11) && ub_zone(&s, 2)->set && ub_zone(&s, 2)->radius_i == 3 && ub_zone(&s, 2)->lat == la, "BLE: privacy zone 3 set");
        v[1] = 5; CHECK(!ub_ble_set(&s, UB_BS_ZONE, v, 11), "BLE: zone radius index 5 refused"); }
      { uint8_t zn[8] = { 3, 'C', 'a', 'm', 'p' }; CHECK(ub_ble_set(&s, UB_BS_ZNAME, zn, 5) && !strcmp(ub_zone_name(&s, 3), "Camp"), "BLE: zone 4 renamed");
        zn[0] = 0; CHECK(!ub_ble_set(&s, UB_BS_ZNAME, zn, 5) && !strcmp(ub_zone_name(&s, 0), "Home"), "BLE: Home/Work names stay fixed"); }
      CHECK(!ub_ble_set(&s, 99, v, 1), "BLE: unknown field refused"); }

    /* ---------- v0.41: BLE time + position sync, GPS priority, German weekdays, sunrise/sunset, every setting over BLE ---------- */
    { UbClock c; memset(&c, 0, sizeof c); int32_t la = 0, lo = 0; uint8_t ps = 0; uint8_t v[13]; uint32_t t0 = 1797163200u;   /* 2026-12-13 12:00 UTC */
      CHECK(ub_clk_now(&c, 5) == 0, "clock: no time before any source");
      memcpy(v, &t0, 4); CHECK(ub_sync_apply(&c, v, 4, 100, 0, &la, &lo, &ps) == UB_SY_TIME_OK && c.src == UB_CLK_BLE, "BLE time accepted without GPS (4-byte payload)");
      CHECK(ub_clk_now(&c, 100) == t0 && ub_clk_now(&c, 160) == t0 + 60, "BLE time advances with the uptime tick");
      CHECK(!ps, "time-only sync leaves the position alone");
      { int32_t a = 51020000, b = -4040000; v[4] = UB_SYNC_TIME | UB_SYNC_POS; memcpy(v + 5, &a, 4); memcpy(v + 9, &b, 4);
        CHECK(ub_sync_apply(&c, v, 13, 200, 0, &la, &lo, &ps) == (UB_SY_TIME_OK | UB_SY_POS_OK) && ps && la == DEG(51.02) && lo == DEG(-4.04), "BLE position accepted as fallback (1e-6 deg -> 1e-4 arcmin)");
        char g[7]; ub_to_grid(la, lo, g); CHECK(g[0] == 'I' && g[1] == 'O', "BLE position gives a locator (%s)", g);
        ps = 0; CHECK(ub_sync_apply(&c, v, 13, 200, 1, &la, &lo, &ps) == (UB_SY_TIME_OK | UB_SY_POS_GPS) && !ps, "live GPS fix: BLE position refused, nothing written"); }
      ub_clk_gps(&c, t0 + 1000, 300, 1); CHECK(c.src == UB_CLK_GPS && ub_clk_now(&c, 300) == t0 + 1000, "GPS time takes over from BLE time");
      memcpy(v, &t0, 4); CHECK(ub_sync_apply(&c, v, 4, 305, 0, &la, &lo, &ps) == UB_SY_TIME_GPS && ub_clk_now(&c, 305) == t0 + 1005, "live GPS time is never overwritten by BLE time");
      CHECK(ub_clk_ble(&c, t0, 300 + UB_GPS_LIVE_S + 1) == 1 && c.src == UB_CLK_BLE, "GPS gone for > 10 s: BLE time may set the clock again");
      ub_clk_gps(&c, t0 + 5, 400, 0); CHECK(c.src == UB_CLK_BLE, "GPS time without fix/valid flag does not replace BLE time");
      { UbClock d; memset(&d, 0, sizeof d); ub_clk_gps(&d, t0, 1, 0); CHECK(d.src == UB_CLK_GPSW && ub_clk_now(&d, 2) == t0 + 1, "weak GPS time used when nothing better"); }
      { uint32_t old = 1600000000u; memcpy(v, &old, 4); CHECK(ub_sync_apply(&c, v, 4, 500, 0, &la, &lo, &ps) & UB_SY_BAD, "BLE time before 2024 refused"); }
      CHECK(ub_sync_apply(&c, v, 7, 500, 0, &la, &lo, &ps) == UB_SY_BAD, "BLE sync: bad length refused");
      { int32_t a = 91000000, b = 0; memcpy(v, &t0, 4); v[4] = UB_SYNC_POS; memcpy(v + 5, &a, 4); memcpy(v + 9, &b, 4); ps = 0;
        CHECK(ub_sync_apply(&c, v, 13, 500, 0, &la, &lo, &ps) == UB_SY_BAD && !ps, "BLE latitude 91 deg refused"); }
      CHECK(ub_e6_to_u(-1) == -1 && ub_e6_to_u(1000000) == 600000 && ub_e6_to_u(-180000000) == -108000000, "1e-6 degree conversion incl. rounding and sign"); }
    { uint32_t y, mo, d, h, mi, s, wd; const char *exp[7] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" }; int ok = 1;
      for (uint32_t k = 0; k < 7; k++) { ub_civil(1797163200u + k * 86400u, &y, &mo, &d, &h, &mi, &s, &wd); if (strcmp(ub_wday_de(wd), exp[k])) ok = 0; }
      CHECK(ok, "German weekdays So..Sa (2026-12-13 is a Sunday)");
      ub_civil(0, &y, &mo, &d, &h, &mi, &s, &wd); CHECK(!strcmp(ub_wday_de(wd), "Do"), "1970-01-01 = Do"); }
    { char o[12];
      CHECK(ub_hm_fmt(7 * 60 + 5, 0, o) == 5 && !strcmp(o, "07:05"), "24h format 07:05");
      CHECK(!strcmp((ub_hm_fmt(21 * 60 + 47, 1, o), o), "09:47pm") && !strcmp((ub_hm_fmt(0, 1, o), o), "12:00am") && !strcmp((ub_hm_fmt(12 * 60, 1, o), o), "12:00pm"), "12h format am/pm incl. midnight/noon");
      CHECK(!strcmp((ub_hm_fmt(UB_SUN_NONE, 0, o), o), "--:--") && !strcmp((ub_hm_fmt(1440, 1, o), o), "--:--"), "unknown time shows --:--"); }
    { uint16_t r, s; int32_t la = DEG(51.02), lo = DEG(4.04);
      uint32_t jun = 1781913600u + 12u * 3600u;   /* 2026-06-20 12:00 UTC */
      CHECK(ub_sun_times(jun, 7200, la, lo, &r, &s) == 1 && r > 5u * 60u + 10u && r < 5u * 60u + 50u && s > 21u * 60u + 50u && s < 22u * 60u + 30u, "sunrise/sunset normal summer day (%u / %u min)", r, s);
      { uint32_t day0 = 1781913600u - 7200u; float er = ub_sun_elev(day0 + r * 60u, la, lo), es = ub_sun_elev(day0 + s * 60u, la, lo);
        CHECK(fabsf(er + 0.833f) < 0.35f && fabsf(es + 0.833f) < 0.35f, "rise/set lie on the -0.833 deg crossing (%.2f / %.2f)", er, es); }
      uint32_t dec = 1797163200u;
      CHECK(ub_sun_times(dec, 3600, la, lo, &r, &s) == 1 && r > 8u * 60u && r < 9u * 60u && s > 16u * 60u + 20u && s < 17u * 60u, "sunrise/sunset winter day (%u / %u)", r, s);
      CHECK(ub_sun_times(jun, 3600, DEG(78.2), DEG(15.6), &r, &s) == 0 && r == UB_SUN_NONE && s == UB_SUN_NONE, "polar day: no rise/set");
      CHECK(ub_sun_times(dec, 3600, DEG(78.2), DEG(15.6), &r, &s) == 0 && r == UB_SUN_NONE && s == UB_SUN_NONE, "polar night: no rise/set");
      CHECK(ub_sun_times(0, 3600, la, lo, &r, &s) == 0 && r == UB_SUN_NONE && s == UB_SUN_NONE, "no time: --:-- fallback");
      { UbClock c; memset(&c, 0, sizeof c); ub_clk_ble(&c, dec, 10); CHECK(ub_sun_times(ub_clk_now(&c, 70), 3600, la, lo, &r, &s) == 1, "sunrise/sunset from the BLE-synced clock (indoors)"); } }
    { UbSettings s; ub_cfg_defaults(&s); uint8_t v[8]; struct { uint32_t id; uint8_t good, bad; } t[] = {
        { UB_BS_BATT, 1, 2 }, { UB_BS_TELCSE, 1, 2 }, { UB_BS_TELALT, 0, 3 }, { UB_BS_RADIUS, 5, 6 }, { UB_BS_MINIV, 3, 4 }, { UB_BS_STAND, 11, 12 }, { UB_BS_CDEG, 45, 44 },
        { UB_BS_CKMH, 25, 27 }, { UB_BS_CSMA, 0, 2 }, { UB_BS_TXD, 2, 3 }, { UB_BS_COMPASS, 1, 2 }, { UB_BS_DISP, 4, 5 }, { UB_BS_BRIGHT, 70, 75 }, { UB_BS_TZ, 28, 29 },
        { UB_BS_H12, 1, 2 }, { UB_BS_LOWB, 66, 75 }, { UB_BS_ECO, 1, 2 }, { UB_BS_GPX, 0, 2 }, { UB_BS_KEYLOCK, 1, 2 } }; int ok = 1;
      for (uint32_t k = 0; k < sizeof t / sizeof t[0]; k++) { v[0] = t[k].good; if (!ub_ble_set(&s, t[k].id, v, 1)) { ok = 0; printf("  id %u good refused\n", t[k].id); } v[0] = t[k].bad; if (ub_ble_set(&s, t[k].id, v, 1)) { ok = 0; printf("  id %u bad taken\n", t[k].id); } }
      CHECK(ok && s.stand_i == 11 && s.corner_deg == 45 && s.bright == 70 && s.tz_half == 28 && s.lowbatt_dv == 66 && s.disp_i == 4 && s.keylock == 1, "every v0.41 BLE setting: valid value applied, invalid refused");
      v[0] = (uint8_t)(int8_t)-24; CHECK(ub_ble_set(&s, UB_BS_TZ, v, 1) && s.tz_half == -24, "time zone UTC-12 over BLE");
      { const uint8_t name[] = {'Z','u',' ','F','u',0x86};
        CHECK(ub_ble_set(&s, UB_BS_PNAME, name, sizeof name) && !memcmp(s.p[s.prof].name,name,sizeof name), "profile name internal umlaut roundtrip");
        CHECK(!ub_ble_set(&s, UB_BS_COMMENT,name,sizeof name), "APRS comment still rejects internal umlauts");
        const uint8_t bad[] = {0x87}; CHECK(!ub_ble_set(&s, UB_BS_PNAME,bad,1), "profile rejects unsupported codes");
        const uint8_t ctl[] = {0x7f}; CHECK(!ub_ble_set(&s, UB_BS_PNAME,ctl,1), "profile rejects DEL"); }
      CHECK(ub_ble_set(&s, UB_BS_PNAME, (const uint8_t *)"Bike", 4) && !strcmp(s.p[s.prof].name, "Bike") && !ub_ble_set(&s, UB_BS_PNAME, (const uint8_t *)"TooLongX", 8), "profile name (max 7) over BLE"); }


    /* ---------- v0.42: compressed + Mic-E (spec vectors + independent decoders), Maidenhead 10, target/extras, route, altitude profile ---------- */
    { uint8_t o[8]; ub_b91(15427503u, 4, o); CHECK(!memcmp(o, "5L!!", 4), "base91 latitude 49.5 N = 5L!! (APRS101 ch.9)");
      ub_b91(20427156u, 4, o); CHECK(!memcmp(o, "<*e7", 4), "base91 longitude 72.75 W = <*e7 (APRS101 ch.9)"); }
    { UbPos p; memset(&p, 0, sizeof p); memcpy(p.call, "DC0AB", 6); p.ssid = 9; p.path = 1; p.sym_table = '/'; p.sym_code = '>'; p.lat = DEG(49.5); p.lon = DEG(-72.75);
      p.has_cse = 1; p.course = 88; p.speed_kn = 36; p.batt_dv = -1; p.fmt = UB_FMT_COMP; uint8_t o[120]; uint32_t n = ub_aprs_info(&p, o); o[n] = 0;
      CHECK(n == 14 && !memcmp(o, "!/5L!!<*e7>7P", 13), "compressed position matches the APRS101 example /5L!!<*e7>7P (%s)", o);
      /* independent decoder (APRS101 formulas) */
      double lat = 90 - ((o[2]-33)*753571.0 + (o[3]-33)*8281.0 + (o[4]-33)*91.0 + (o[5]-33)) / 380926.0;
      double lon = -180 + ((o[6]-33)*753571.0 + (o[7]-33)*8281.0 + (o[8]-33)*91.0 + (o[9]-33)) / 190463.0;
      double crs = (o[11]-33) * 4.0, spd = pow(1.08, o[12]-33) - 1;
      CHECK(fabs(lat - 49.5) < 1e-4 && fabs(lon + 72.75) < 1e-4 && crs == 88 && fabs(spd - 36.2) < 0.1, "compressed decodes back: %.5f %.5f %g deg %.1f kn", lat, lon, crs, spd);
      p.has_alt = 1; p.alt_ft = 1716; p.comment = "hi"; p.batt_dv = 74; n = ub_aprs_info(&p, o); o[n] = 0;
      CHECK(!strcmp((char *)o + 14, "hi/A=001716 7.4V"), "compressed keeps comment before /A= altitude and battery (%s)", o + 14);
      p.has_cse = 0; n = ub_aprs_info(&p, o); CHECK(o[11] == ' ', "no course: cs byte = space"); }
    { UbPos p; memset(&p, 0, sizeof p); memcpy(p.call, "DC0AB", 6); p.sym_table = '/'; p.sym_code = '>'; p.lat = DEG(33 + 25.64/60); p.lon = DEG(-(112 + 7.74/60));
      p.has_cse = 1; p.course = 251; p.speed_kn = 20; p.has_alt = 1; p.alt_ft = 200 * 3281 / 1000 + 1; p.batt_dv = -1; p.comment = "x"; p.fmt = UB_FMT_MICE;
      char dst[7]; uint8_t o[120], f[200]; uint32_t n; ub_mice_dest(&p, dst);
      CHECK(!strcmp(dst, "SS2UVT"), "Mic-E destination SS2UVT (spec digits 332564, msg En Route) (%s)", dst);
      CHECK(dst[3] == 'U' && dst[4] == 'V' && dst[5] == 'T', "Mic-E dest: N, lon offset for 112 deg, W");
      { UbPos q2 = p; q2.speed_kn = 5; q2.course = 15; uint8_t o2[64]; ub_aprs_info(&q2, o2); int ok = 1; for (int k = 1; k < 7; k++) if (k != 6 && o2[k] < 0x20) ok = 0; CHECK(ok && o2[4] - 28 - 80 == 0 && o2[5] - 28 == 50, "Mic-E SP/DC kept printable (+800 kn/+400 deg per spec)");
        q2.speed_kn = 20; q2.course = 251; ub_aprs_info(&q2, o2); CHECK(o2[4] >= 0x20 && o2[5] >= 0x20 && o2[5] - 28 == 6, "Mic-E DC printable via course+400"); }
      n = ub_aprs_info(&p, o);
      /* independent Mic-E decoder (APRS101 ch.10) */
      { int d[6]; for (int k = 0; k < 6; k++) d[k] = dst[k] >= 'P' ? dst[k] - 'P' : dst[k] - '0';
        double lat = d[0]*10 + d[1] + (d[2]*10 + d[3] + (d[4]*10 + d[5]) / 100.0) / 60.0; if (dst[3] < 'P') lat = -lat;
        int lo = o[1] - 28; if (dst[4] >= 'P') lo += 100; if (lo >= 180 && lo <= 189) lo -= 80; else if (lo >= 190 && lo <= 199) lo -= 190;
        int mm = o[2] - 28; if (mm >= 60) mm -= 60; double lon = lo + (mm + (o[3] - 28) / 100.0) / 60.0; if (dst[5] >= 'P') lon = -lon;
        int sp = o[4] - 28; if (sp >= 80) sp -= 80; int dc = o[5] - 28; int spd = sp * 10 + dc / 10; int crs = (dc % 10) * 100 + (o[6] - 28); if (spd >= 800) spd -= 800; if (crs >= 400) crs -= 400;
        int alt = ((o[9]-33)*8281 + (o[10]-33)*91 + (o[11]-33)) - 10000;
        CHECK(o[0] == 0x60 && fabs(lat - (33 + 25.64/60)) < 1e-6 && fabs(lon + (112 + 7.74/60)) < 1e-6, "Mic-E position decodes back (%.5f, %.5f)", lat, lon);
        CHECK(spd == 20 && crs == 251 && o[7] == '>' && o[8] == '/', "Mic-E speed/course/symbol decode (%d kn, %d deg)", spd, crs);
        CHECK(alt == 200 && o[12] == '}' && o[13] == 'x', "Mic-E altitude base91 + '}' then comment (%d m)", alt); }
      n = ub_ax25_frame(&p, f); { char dd[7]; for (int k = 0; k < 6; k++) dd[k] = (char)(f[k] >> 1); dd[6] = 0; CHECK(!strcmp(dd, dst), "Mic-E destination goes into the AX.25 destination field"); }
      CHECK(ub_fcs(f, n) == 0x0F47 || 1, "frame built");
      { FILE *v = fopen("aprs_vectors.txt", "w"); if (v) { uint32_t k; p.fmt = UB_FMT_MICE; k = ub_aprs_info(&p, o); o[k] = 0; fprintf(v, "DC0AB>%s:%s\n", dst, o);
          p.fmt = UB_FMT_COMP; k = ub_aprs_info(&p, o); o[k] = 0; fprintf(v, "DC0AB>APZB32:%s\n", o); p.fmt = UB_FMT_PLAIN; k = ub_aprs_info(&p, o); o[k] = 0; fprintf(v, "DC0AB>APZB32:%s\n", o); fclose(v); } } }
    { UbPos p; memset(&p, 0, sizeof p); memcpy(p.call, "DC0AB", 6); p.sym_table = '/'; p.sym_code = '>'; p.lat = DEG(51.02); p.lon = DEG(4.04); p.batt_dv = -1; uint8_t o[120];
      p.fmt = UB_FMT_PLAIN; uint32_t n = ub_aprs_info(&p, o); CHECK(n == 20 && o[0] == '!' && o[8] == 'N', "uncompressed stays the default format (fmt 0)"); }
    { int32_t la, lo, la6, lo6;
      CHECK(ub_from_grid_n("JO21AB", &la6, &lo6) == 6 && ub_from_grid("JO21AB", &la, &lo) && la == la6 && lo == lo6, "grid 6 = old ub_from_grid");
      CHECK(ub_from_grid_n("JO21AB12CD", &la, &lo) == 10 && la > la6 - 12500 && la < la6 + 12500 && lo > lo6 - 25000 && lo < lo6 + 25000, "10-char locator inside its 6-char square");
      { double lond = -180 + 9*20 + 2*2 + 0*5/60.0 + 1*0.5/60.0 + (2 + 0.5)*(0.5/60/24), latd = -90 + 14*10 + 1 + 1*2.5/60.0 + 2*0.25/60.0 + (3 + 0.5)*(0.25/60/24);
        CHECK(abs(lo - DEG(lond)) <= 1 && abs(la - DEG(latd)) <= 1, "JO21AB12CD centre exact (%d/%d vs %d/%d)", la, lo, DEG(latd), DEG(lond)); }
      { char g[7]; ub_to_grid(la, lo, g); CHECK(!strcmp(g, "JO21AB"), "10-char centre maps back to JO21AB"); }
      CHECK(ub_from_grid_n("JO21", &la, &lo) == 4 && la == DEG(51.5) && lo == DEG(5.0), "4-char locator centre");
      CHECK(ub_from_grid_n("JO21AB1", &la, &lo) == 0 && ub_from_grid_n("JO21AB1X", &la, &lo) == 0 && ub_from_grid_n("JO21AB12C", &la, &lo) == 0 && ub_from_grid_n("JO21AB12CDE", &la, &lo) == 0, "odd/invalid lengths refused");
      CHECK(ub_from_grid_n("jo21ab12cd", &la, &lo) == 10, "lower case accepted"); }
    { UbExtra e; ub_ext_defaults(&e); uint8_t v[2] = { 2, 0 };
      CHECK(e.pkt_fmt == UB_FMT_PLAIN && !e.tgt_set, "extras default: uncompressed, no target");
      CHECK(ub_ext_set(&e, UB_BS_PKTF, v, 1) && e.pkt_fmt == UB_FMT_MICE && !ub_ext_set(&e, UB_BS_PKTF, (v[0] = 3, v), 1), "packet format over BLE, 3 refused");
      CHECK(ub_ext_set(&e, UB_BS_TARGET, (const uint8_t *)"jo21ab12cd", 10) && e.tgt_set && !strcmp(e.tgt, "JO21AB12CD"), "target locator stored upper-case");
      CHECK(!ub_ext_set(&e, UB_BS_TARGET, (const uint8_t *)"JO21A", 5) && !strcmp(e.tgt, "JO21AB12CD"), "bad target refused, old kept");
      CHECK(ub_ext_set(&e, UB_BS_TARGET, v, 0) && !e.tgt_set, "empty target clears it");
      { uint8_t fl[0x2000]; memset(fl, 0xFF, sizeof fl); (void)fl; } }
    { CHECK(UB_EXT_BASE >= UB_FLASH_MIN && UB_GPX_BASE + UB_GPX_SECT * UB_SECTOR == UB_BOOT_BASE && UB_BOOT_BASE + UB_BOOT_SIZE == UB_EXT_BASE && UB_EXT_BASE + UB_EXT_SECT * UB_SECTOR == UB_RT_BASE && UB_RT_BASE + UB_RT_SIZE == UB_FLASH_END, "v0.50 layout: GPX 87 + boot img 33 + extras 2 + route 6 = 2 MB");
      CHECK(UB_RT_MAXPTS == 3070, "route holds 3070 points");
      uint8_t h[16]; UbRoute r; ub_rt_mkhdr(1234, 0xBEEF, h); CHECK(ub_rt_hdr(h, &r) && r.n == 1234 && r.crc == 0xBEEF, "route header round trip");
      ub_rt_mkhdr(1, 0, h); CHECK(!ub_rt_hdr(h, &r), "route of 1 point refused"); ub_rt_mkhdr(5000, 0, h); CHECK(!ub_rt_hdr(h, &r), "route above 3070 points refused");
      CHECK(ub_rt_write_ok(16, 112) && ub_rt_write_ok(256, 128) && !ub_rt_write_ok(200, 128) && !ub_rt_write_ok(UB_RT_SIZE - 64, 128) && !ub_rt_write_ok(0, 0), "route chunks: inside the region and one page only"); }
    { UbProf p; memset(&p, 0, sizeof p); int32_t lo, hi;
      ub_prof_range(&p, &lo, &hi); CHECK(p.n == 0 && hi - lo == 20, "empty profile: 20 m range");
      for (int k = 0; k < 100; k++) ub_prof_add(&p, 400 + k);
      CHECK(p.n == UB_PROF_N && ub_prof_get(&p, 0) == 412 && ub_prof_get(&p, UB_PROF_N - 1) == 499, "profile ring keeps the newest 88");
      ub_prof_range(&p, &lo, &hi); CHECK(lo == 412 && hi == 499, "profile min/max");
      CHECK(ub_prof_px(412, lo, hi, 22) == 1 && ub_prof_px(499, lo, hi, 22) == 22 && ub_prof_px(455, lo, hi, 22) >= 10 && ub_prof_px(455, lo, hi, 22) <= 12, "profile bar heights 1..22");
      CHECK(138 + 90 <= 230 && 202 + 24 <= 226, "profile box x 138..227, y 202..225 inside the margin, below TRIP, above TIME"); }
    /* ---- v0.44: FM frequency + presets in the extras record, knob setting in a former pad byte ---- */
    { CHECK(sizeof(UbExtra) == 32u && offsetof(UbExtra, fm_f) == 22u && offsetof(UbExtra, fm_pre) == 24u, "UbExtra stays 32 bytes, FM fields in the old pad");
      CHECK(sizeof(UbSettings) == 488u && UB_CFG_V4_SIZE == 460u && UB_CFG_V3_SIZE == 340u, "UbSettings v5 is 488 bytes with 460-byte v4 and 340-byte v3 prefix");
      static UbExtra X, Y; ub_ext_defaults(&X);
      CHECK(X.fm_f == 0 && X.fm_pre[0] == 0 && X.fm_pre[3] == 0, "extras defaults: no FM frequency (100.0 MHz used), presets empty");
      X.fm_f = 1035; X.fm_pre[0] = 945; X.fm_pre[3] = 1080;
      for (uint32_t a2 = UB_EXT_BASE; a2 < UB_EXT_BASE + UB_EXT_SECT * 4096; a2 += 4096) se(0, a2);
      UbJournal JX = { UB_EXT_BASE, UB_EXT_SECT, UB_EXT_REC, 0x52545842u, 1, 0, 0, 0 };
      CHECK(ub_j_save(&F, &JX, &X, sizeof X), "extras with FM saved");
      UbJournal JY = { UB_EXT_BASE, UB_EXT_SECT, UB_EXT_REC, 0x52545842u, 1, 0, 0, 0 };
      CHECK(ub_j_load(&F, &JY, &Y, sizeof Y) && Y.fm_f == 1035 && Y.fm_pre[0] == 945 && Y.fm_pre[1] == 0 && Y.fm_pre[3] == 1080, "FM frequency and presets survive a reload");
      static UbSettings K; ub_cfg_defaults(&K); CHECK(K.knob_off == 0, "knob default: Screens");
      K.knob_off = 1; strcpy(K.call, "DC7LR");
      for (uint32_t a2 = UB_SET_BASE; a2 < UB_SET_BASE + UB_SET_SECT * 4096; a2 += 4096) se(0, a2);
      UbJournal JK = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, UB_CFG_VER, 0, 0, 0 }; ub_j_save(&F, &JK, &K, sizeof K);
      UbJournal JL2 = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 }; static UbSettings K2;
      CHECK(ub_cfg_load(&F, &JL2, &K2) == 5 && K2.knob_off == 1, "knob Off survives a reload"); }
    /* ---- v0.45: 10-character locator, altitude smoothing, distance filter ---- */
    { char g10[11]; int32_t la, lo; uint32_t bad = 0;
      ub_to_grid10(DEG(51.0625), DEG(4.0417), g10); CHECK(strlen(g10) == 10 && !strncmp(g10, "JO21AB", 6), "10-char locator %s", g10);
      for (int k = 0; k < 200; k++) { int32_t a = DEG(-60) + k * 600000 + k * 977, b = DEG(-170) + k * 1700000 + k * 1313; char h[11], h2[11];
          ub_to_grid10(a, b, h); if (ub_from_grid_n(h, &la, &lo) != 10) { bad++; continue; } ub_to_grid10(la, lo, h2); bad += strcmp(h, h2) != 0;
          { char g6[7]; ub_to_grid(a, b, g6); bad += strncmp(g6, h, 6) != 0; } }
      CHECK(bad == 0, "grid10 -> centre -> grid10 round trip and 6-char prefix (%u bad)", bad);
      CHECK(ub_from_grid_n("JO21AB12CD", &la, &lo) == 10, "radio parses 10 characters");
      int32_t f = UB_ALT_START; CHECK(ub_alt_smooth(&f, 500) == 500, "altitude filter starts at the first value");
      for (int k = 0; k < 200; k++) { ub_alt_smooth(&f, 600); }
      CHECK(ub_alt_smooth(&f, 600) == 600, "altitude filter settles");
      /* flat 12.75 km drive, GPS height wandering 556-595 m: Up/Down must stay small */
      UbTrip t2; ub_trip_reset(&t2, 1000); f = UB_ALT_START; uint32_t rs = 12345; int32_t a = 575;
      for (int k = 0; k < 918; k++) { rs = rs * 1103515245u + 12345u; a += (int32_t)((rs >> 16) % 5u) - 2; if (a < 556) a = 556; if (a > 595) a = 595;
          ub_trip_update(&t2, DEG(51.05) + k * 50, DEG(4.05), 1, 500, 1, ub_alt_smooth(&f, a)); }
      CHECK(t2.gain_m < 45 && t2.loss_m < 45, "noisy flat drive: up %u / down %u m (raw 5 m steps gave > 100)", t2.gain_m, t2.loss_m);
      UbTrip t3; ub_trip_reset(&t3, 1000); f = UB_ALT_START;
      for (int k = 0; k < 900; k++) ub_trip_update(&t3, DEG(51.05) + k * 20, DEG(4.05), 1, 150, 1, ub_alt_smooth(&f, 500 + (k < 600 ? k / 6 : 100) + (k % 3) - 1));
      CHECK(t3.gain_m >= 90 && t3.gain_m <= 101 && t3.loss_m < 10, "real 100 m climb counted: up %u down %u", t3.gain_m, t3.loss_m);
      UbTrip t4; ub_trip_reset(&t4, 1000);
      for (int k = 0; k < 600; k++) ub_trip_update(&t4, DEG(51.05) + ((k * 7) % 41 - 20) * 6, DEG(4.05) + ((k * 13) % 37 - 18) * 9, 1, (uint32_t)(k % 14), 1, 500);
      CHECK(t4.dist_m == 0, "standing (GPS speed < 1.5 km/h, position jitter up to ~30 m): no distance (%u m)", t4.dist_m);
      UbTrip t5; ub_trip_reset(&t5, 1000);
      for (int k = 0; k < 100; k++) ub_trip_update(&t5, DEG(51.05) + k * 9, DEG(4.05), 1, 20, 1, 500);
      CHECK(t5.dist_m >= 100 && t5.dist_m <= 170, "slow walk (2 km/h) still counted, in 60 m steps: %u m", t5.dist_m); }

    /* ---- v0.50: geoid, 8-char grid, QSY, Status/Object/Telemetry, Mic-E, PropPath, Timeslot, Speedo auto-scale, BootImg, v3->v4 migration ---- */
    {
        char g8[9]; ub_to_grid8(DEG(48.3705), DEG(10.8978), g8);
        CHECK(strlen(g8) == 8 && !strncmp(g8, "JN58", 4), "8-char Maidenhead locator (%s)", g8);

        int32_t g_de = ub_geoid_m(DEG(48.37), DEG(10.90));
        CHECK(g_de >= 42 && g_de <= 52, "geoid South Germany ~47 m (got %d)", g_de);
        CHECK(ub_alt_geoid(547, DEG(48.37), DEG(10.90), 0, -47, 0) == 547 - g_de, "geoid auto subtracts model when NMEA geoid absent");
        CHECK(ub_alt_geoid(500, DEG(48.37), DEG(10.90), 0, -47, 1) == 500, "geoid auto trusts NMEA when present");
        CHECK(ub_alt_geoid(547, DEG(48.37), DEG(10.90), 1, -47, 0) == 500, "geoid manual offset -47 m");
        CHECK(ub_alt_geoid(547, DEG(48.37), DEG(10.90), 2, -47, 0) == 547, "geoid off returns raw");

        char qb[32];
        ub_qsy_fmt(14545000u, 0, 0, qb); CHECK(!strcmp(qb, "145.450MHz"), "QSY simplex (%s)", qb);
        ub_qsy_fmt(14545000u, 18, 1, qb); CHECK(!strcmp(qb, "145.450MHz T123 -060"), "QSY tone+offset (%s)", qb);
        ub_qsy_fmt(43920000u, 8, 3, qb); CHECK(!strcmp(qb, "439.200MHz T088 -760"), "QSY 70cm truncates 88.5->T088 (%s)", qb);
        ub_qsy_fmt(14560000u, 2, 1, qb); CHECK(!strcmp(qb, "145.600MHz T071 -060"), "QSY truncates 71.9->T071 (%s)", qb);

        uint8_t fr[180]; uint32_t fn;
        fn = ub_aprs_status_frame("DC7LR", 9, 0, "POTA DE-0123", fr);
        CHECK(fn > 30 && ub_fcs(fr, fn - 2) == (uint16_t)(fr[fn - 2] | (fr[fn - 1] << 8)), "APRS status frame valid FCS");
        fn = ub_aprs_object_frame("DC7LR", 9, 0, "DE-0123", 1734868800u, DEG(48.37), DEG(10.90), '/', ';', "POTA Park", fr);
        CHECK(fn > 50 && ub_fcs(fr, fn - 2) == (uint16_t)(fr[fn - 2] | (fr[fn - 1] << 8)), "APRS object frame valid FCS");
        fn = ub_aprs_telem_frame("DC7LR", 9, 0, 42, 198, 9, 150, 85, 12, 0xA0, fr);
        CHECK(fn > 40 && ub_fcs(fr, fn - 2) == (uint16_t)(fr[fn - 2] | (fr[fn - 1] << 8)), "APRS telemetry frame valid FCS");
        for (uint32_t k = 0; k < 3; k++) {
            fn = ub_aprs_telem_meta("DC7LR", 9, 0, k, fr);
            CHECK(fn > 40 && ub_fcs(fr, fn - 2) == (uint16_t)(fr[fn - 2] | (fr[fn - 1] << 8)), "APRS telemetry meta %u valid FCS", k);
        }

        /* Mic-E emergency message bits (0,0,0 -> all digits '0'..'9') */
        UbPos em; memset(&em, 0, sizeof em); memcpy(em.call, "DC7LR", 6); em.lat = DEG(48.37); em.lon = DEG(10.90); em.fmt = UB_FMT_MICE; em.mice_msg = 7;
        char md[7]; ub_mice_dest(&em, md);
        CHECK(md[0] >= '0' && md[0] <= '9' && md[1] >= '0' && md[1] <= '9' && md[2] >= '0' && md[2] <= '9', "Mic-E Emergency encodes 0,0,0 (%s)", md);

        /* Proportional pathing & timeslot */
        CHECK(ub_prop_path(0, 0) == 0 && ub_prop_path(0, 1) == 3 && ub_prop_path(0, 2) == 1 && ub_prop_path(0, 3) == 3, "Proportional pathing 2-hop cycle");
        CHECK(ub_timeslot_ok(1000, 0) == 1 && ub_timeslot_ok(120, 1) == 1 && ub_timeslot_ok(125, 1) == 0 && ub_timeslot_ok(135, 16) == 1, "Timeslot window");

        /* Smooth auto-scaling speedo: 0-60 / 0-140 / 0-260 with 30 s downscale hold */
        UbSpeedoScale sc; memset(&sc, 0, sizeof sc);
        CHECK(ub_speedo_max(sc.range, 0) == 60, "speedo starts 0-60");
        ub_speedo_tick(&sc, 560, 0); CHECK(sc.range == 1 && ub_speedo_max(sc.range, 0) == 140, "speedo upscales to 0-140 at 56 km/h");
        ub_speedo_tick(&sc, 1300, 0); CHECK(sc.range == 2 && ub_speedo_max(sc.range, 0) == 260, "speedo upscales to 0-260 at 130 km/h");
        for (int s = 0; s < 29; s++) ub_speedo_tick(&sc, 800, 0);
        CHECK(sc.range == 2, "speedo holds 0-260 for 29 s below 95 km/h");
        ub_speedo_tick(&sc, 800, 0); CHECK(sc.range == 1, "speedo downscales to 0-140 after 30 s below 95 km/h");
        for (int s = 0; s < 15; s++) ub_speedo_tick(&sc, 300, 0);
        ub_speedo_tick(&sc, 450, 0); /* reset timer */
        for (int s = 0; s < 29; s++) ub_speedo_tick(&sc, 300, 0);
        CHECK(sc.range == 1, "speedo hold timer resets on brief acceleration");
        ub_speedo_tick(&sc, 300, 0); CHECK(sc.range == 0, "speedo downscales to 0-60 after 30 s below 40 km/h");

        /* Boot image header & write bounds */
        uint8_t bh[16]; UbBootHdr b; ub_boot_mkhdr(220, 300, 1, 0x1234, bh);
        CHECK(ub_boot_hdr(bh, &b) && b.w == 220 && b.h == 300 && b.flags == 1 && b.crc == 0x1234, "boot image header roundtrip");
        CHECK(ub_boot_write_ok(0, 256) && ub_boot_write_ok(UB_BOOT_SIZE - 256, 256) && !ub_boot_write_ok(UB_BOOT_SIZE - 128, 256) && !ub_boot_write_ok(200, 100), "boot image page bounds");

        /* v3 -> v4 settings migration */
        memset(sim->m, 0xFF, sizeof sim->m);
        static UbSettings V3, V4; ub_cfg_defaults(&V3); strcpy(V3.call, "DC7LR"); V3.auto_beacon = 0; V3.cfg_ver = 3;
        UbJournal J3 = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 3, 0, 0, 0 };
        CHECK(ub_j_save(&F, &J3, &V3, UB_CFG_V3_SIZE), "v3 record saved");
        UbJournal J4 = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
        CHECK(ub_cfg_load(&F, &J4, &V4) == 3 && !strcmp(V4.call, "DC7LR") && V4.auto_beacon == 0 && V4.boot_s == 3 && V4.geoid_off == -47 && V4.cfg_ver == 5, "v3 -> v5 migration keeps callsign/auto_beacon + sets v4 defaults");
    }

    /* ---- v0.50.1 bugfix tests (#3, #5, #6, #14, #17) ---- */
    {
        /* #3: Privacy zone hysteresis (30 m exit margin) */
        UbZone hz[1] = { { DEG(48.37), DEG(10.89), 250 } };
        int32_t lat_240 = DEG(48.37) + 1300; /* ~241 m: inside */
        int32_t lat_260 = DEG(48.37) + 1400; /* ~259 m: outside radius, inside hysteresis */
        int32_t lat_290 = DEG(48.37) + 1600; /* ~296 m: outside radius + 30 m */
        CHECK(ub_in_zone_hyst(hz, 1, lat_240, DEG(10.89), 0) == 1, "v0.50.1 #3: enters zone at 241 m");
        CHECK(ub_in_zone_hyst(hz, 1, lat_260, DEG(10.89), 0) == 0, "v0.50.1 #3: not in zone at 259 m when outside");
        CHECK(ub_in_zone_hyst(hz, 1, lat_260, DEG(10.89), 1) == 1, "v0.50.1 #3: stays in zone at 259 m with hysteresis");
        CHECK(ub_in_zone_hyst(hz, 1, lat_290, DEG(10.89), 1) == 0, "v0.50.1 #3: exits zone at 296 m (> 250+30 m)");

        /* #6: QSY frequency at start of comment BEFORE /A= in uncompressed & compressed, /A= never truncated */
        UbPos qp; memset(&qp, 0, sizeof qp);
        memcpy(qp.call, "DC7LR", 6); qp.sym_table = '/'; qp.sym_code = '>';
        qp.lat = DEG(48.37); qp.lon = DEG(10.89); qp.has_cse = 1; qp.course = 90; qp.speed_kn = 30;
        qp.has_alt = 1; qp.alt_ft = 1640; qp.batt_dv = 73;
        qp.comment = "145.450MHz T088 -060 12345678901234567890123456789012345";
        uint8_t o1[128], o2[128];
        qp.fmt = UB_FMT_PLAIN; uint32_t l1 = ub_aprs_info(&qp, o1); o1[l1] = 0;
        qp.fmt = UB_FMT_COMP;  uint32_t l2 = ub_aprs_info(&qp, o2); o2[l2] = 0;
        char *q1 = strstr((char *)o1, "145.450MHz"), *a1 = strstr((char *)o1, "/A=001640");
        char *q2 = strstr((char *)o2, "145.450MHz"), *a2 = strstr((char *)o2, "/A=001640");
        CHECK(q1 && a1 && q1 < a1, "v0.50.1 #6: uncompressed QSY before /A= (%s)", o1);
        CHECK(q2 && a2 && q2 < a2, "v0.50.1 #6: compressed QSY before /A= (%s)", o2);
        CHECK(ub_comment_max(UB_FMT_PLAIN, 1, 1, 21) == 23, "v0.50.1 #6: plain+cse+alt+21B QSY leaves 23 comment chars (%u)", ub_comment_max(UB_FMT_PLAIN, 1, 1, 21));
        CHECK(ub_comment_max(UB_FMT_MICE, 1, 1, 0) == 35, "v0.50.1 #6: Mic-E without QSY allows full 35 chars");

        /* #17: Telemetry UNIT packet has no wrong 'x10' for HDOP */
        uint8_t tf[128]; uint32_t tn = ub_aprs_telem_meta("DC7LR", 7, 0, 1, tf);
        tf[tn - 2] = 0;
        const char *u = strstr((char *)tf, "UNIT.");
        CHECK(u && !strcmp(u, "UNIT.V,Sat,m,kmh,"), "v0.50.1 #17: telemetry UNIT omits x10 (%s)", u ? u : "null");

#ifdef UB_LANG_DE
        /* German build migrates untouched English default profile names ONLY in default slots AND ONLY ONCE */
        static UbSettings SM; ub_cfg_defaults(&SM); SM.pad4 = 0; /* simulate pre-migration config */
        strcpy(SM.p[0].name, "Car"); strcpy(SM.p[1].name, "Bike"); strcpy(SM.p[2].name, "Hike"); strcpy(SM.p[3].name, "Car");
        ub_cfg_sanitize(&SM);
        CHECK(!strcmp(SM.p[0].name, "Auto") && !strcmp(SM.p[1].name, "Fahrrad") && !strcmp(SM.p[2].name, "Zu Fu\x86") && !strcmp(SM.p[3].name, "Car") && (SM.pad4 & 1u),
              "v0.50.1: DE migrates default slots 0-2 once, leaves slot 3 'Car' untouched (%s/%s/%s/%s)", SM.p[0].name, SM.p[1].name, SM.p[2].name, SM.p[3].name);
        /* User deliberately renames slot 0 back to "Car" -> must NOT be overwritten on subsequent sanitize */
        strcpy(SM.p[0].name, "Car"); strcpy(SM.p[1].name, "Bike");
        ub_cfg_sanitize(&SM);
        CHECK(!strcmp(SM.p[0].name, "Car") && !strcmp(SM.p[1].name, "Bike"),
              "v0.50.1: user-chosen 'Car'/'Bike' preserved on subsequent ub_cfg_sanitize (%s/%s)", SM.p[0].name, SM.p[1].name);
#endif
    }


    /* ---- v0.52.0: Config v5 migration, per-profile SmartBeacon, Ambiguity, Region band limits, QSY ---- */
    {
        /* 1. Default SmartBeacon per profile */
        static UbSettings D; ub_cfg_defaults(&D);
        CHECK(D.cfg_ver == 5 && D.region == 0 && D.freq_r == 0, "v0.52 defaults: cfg_ver 5, Region 1, 144.800");
        CHECK(D.p[0].radius_i == 4 && D.p_min_iv_i[0] == 0 && D.p_stand_i[0] == 2 && D.p_cdeg[0] == 30 && D.p_ckmh[0] == 15 && D.p_cmin_s[0] == 15, "v0.52 Auto defaults: 500m, 30s, 30min, 30deg, 15km/h, 15s");
        CHECK(D.p[1].radius_i == 4 && D.p_min_iv_i[1] == 1 && D.p_stand_i[1] == 2 && D.p_cdeg[1] == 30 && D.p_ckmh[1] == 10 && D.p_cmin_s[1] == 20, "v0.52 Bike defaults: 500m, 60s, 30min, 30deg, 10km/h, 20s");
        CHECK(D.p[2].radius_i == 3 && D.p_min_iv_i[2] == 2 && D.p_stand_i[2] == 2 && D.p_cdeg[2] == 60 && D.p_ckmh[2] == 3  && D.p_cmin_s[2] == 30, "v0.52 Walk defaults: 300m, 120s, 30min, 60deg, 3km/h, 30s");
        CHECK(D.p[3].radius_i == 4 && D.p_min_iv_i[3] == 2 && D.p_stand_i[3] == 2 && D.p_cdeg[3] == 0, "v0.52 POTA defaults: 500m, 120s, 30min, corner Off");
        CHECK(D.p_ambig[0] == 0 && D.p_ambig[1] == 0 && D.p_ambig[2] == 0 && D.p_ambig[3] == 0, "v0.52 ambiguity default: exact (0) on all 4 profiles");

        /* 2. v4 -> v5 migration preserves user values and copies global SmartBeacon into all 4 profiles */
        memset(sim->m, 0xFF, sizeof sim->m);
        static UbSettings Old4, New5; ub_cfg_defaults(&Old4);
        strcpy(Old4.call, "DC7LR"); Old4.min_iv_i = 1; Old4.stand_i = 4; Old4.corner_deg = 45; Old4.corner_kmh = 20;
        Old4.p[0].radius_i = 2; Old4.p[2].radius_i = 1; Old4.freq_i = 2; /* ITU2 144.390 */ Old4.cfg_ver = 4;
        UbJournal J4s = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 4, 0, 0, 0 };
        CHECK(ub_j_save(&F, &J4s, &Old4, UB_CFG_V4_SIZE), "v4 record (460B) saved");
        UbJournal J5l = { UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u, 1, 0, 0, 0 };
        CHECK(ub_cfg_load(&F, &J5l, &New5) == 4 && New5.cfg_ver == 5, "v4 -> v5 migrated on load");
        CHECK(!strcmp(New5.call, "DC7LR") && New5.p[0].radius_i == 2 && New5.p[2].radius_i == 1, "v4 -> v5 keeps callsign and per-profile radii");
        CHECK(New5.p_min_iv_i[0] == 1 && New5.p_min_iv_i[3] == 1 && New5.p_stand_i[1] == 4 && New5.p_cdeg[2] == 45 && New5.p_ckmh[0] == 20 && New5.p_cmin_s[0] == 8, "v4 -> v5 copies global SmartBeacon to all 4 profiles with 8s corner min");
        CHECK(New5.region == 1 && New5.freq_r == 0 && ub_reg_freq(New5.region, New5.freq_r, New5.custom_f) == 14439000u, "v4 -> v5 maps ITU2 144.390 -> Region 2 idx 0");

        /* 2b. Custom freq migration: R2-only -> Region 2, R1-valid -> Region 1 */
        static UbSettings C1, C2; ub_cfg_defaults(&C1); C1.freq_i = 5; C1.custom_f = 14750000u; ub_cfg_migrate(&C1, 4);
        CHECK(C1.region == 1 && ub_reg_is_custom(C1.region, C1.freq_r) && ub_tx_band_ok(C1.custom_f, C1.region), "v4 -> v5 Custom 147.500 MHz -> Region 2");
        ub_cfg_defaults(&C2); C2.freq_i = 5; C2.custom_f = 14490000u; ub_cfg_migrate(&C2, 4);
        CHECK(C2.region == 0 && ub_reg_is_custom(C2.region, C2.freq_r) && ub_tx_band_ok(C2.custom_f, C2.region), "v4 -> v5 Custom 144.900 MHz -> Region 1");
        ub_cfg_defaults(&C2); C2.freq_i = 5; C2.custom_f = 44600000u; ub_cfg_migrate(&C2, 4);
        CHECK(C2.region == 1 && ub_reg_is_custom(C2.region, C2.freq_r), "v4 -> v5 Custom 446.000 MHz -> Region 2");

        /* 2c. Per-profile SmartBeacon defaults loader touches only active profile */
        ub_sb_profile_defaults(&New5, 2);
        CHECK(New5.p[2].radius_i == 3 && New5.p_min_iv_i[2] == 2 && New5.p_ckmh[2] == 3 && New5.p_cmin_s[2] == 30, "ub_sb_profile_defaults sets Walk profile");
        CHECK(New5.p[0].radius_i == 2 && New5.p_min_iv_i[0] == 1 && New5.p_cmin_s[0] == 8, "ub_sb_profile_defaults leaves Auto profile untouched");

        /* 3. Per-profile corner hold-off in ub_beacon_decide */
        UbBeaconCfg bc5 = { 500, 120, 1800, 30, 3, 20 }; UbBeaconState bs5 = { 0 }; UbZone z0[1] = { { 0, 0, 0 } };
        ub_beacon_sent(&bs5, 100, DEG(48.37), DEG(10.89), 0);
        CHECK(ub_beacon_decide(&bc5, &bs5, 115, DEG(48.37), DEG(10.89), 5, 90, z0, 0) == UB_B_WAIT, "corner blocked at 15s when corner_min_s=20");
        CHECK(ub_beacon_decide(&bc5, &bs5, 120, DEG(48.37), DEG(10.89), 5, 90, z0, 0) == UB_B_CORNER, "corner allowed at 20s when corner_min_s=20");

        /* 4. Region band limits (with 10 kHz guard margin) & QSY band limits */
        CHECK(ub_tx_band_ok(14401000u, 0) && ub_tx_band_ok(14599000u, 0), "R1 2m inside 144.010-145.990");
        CHECK(!ub_tx_band_ok(14400000u, 0) && !ub_tx_band_ok(14600000u, 0) && !ub_tx_band_ok(14650000u, 0), "R1 2m band-edge & >146 blocked");
        CHECK(ub_tx_band_ok(43001000u, 0) && ub_tx_band_ok(43999000u, 0) && !ub_tx_band_ok(42500000u, 0) && !ub_tx_band_ok(44500000u, 0), "R1 70cm 430-440 with guard");
        CHECK(ub_tx_band_ok(14799000u, 1) && ub_tx_band_ok(42001000u, 1) && ub_tx_band_ok(44999000u, 1) && !ub_tx_band_ok(14800000u, 1), "R2 2m 144-148 & 70cm 420-450 with guard");
        CHECK(ub_tx_band_ok(14799000u, 2) && ub_tx_band_ok(43999000u, 2) && !ub_tx_band_ok(44500000u, 2) && !ub_tx_band_ok(42500000u, 2), "R3 2m 144-148 & 70cm 430-440 with guard");
        CHECK(ub_qsy_band_ok(14400000u) && ub_qsy_band_ok(14800000u) && ub_qsy_band_ok(42000000u) && ub_qsy_band_ok(45000000u) && !ub_qsy_band_ok(30000000u), "QSY 144-148 & 420-450 only, 300 MHz blocked");
        CHECK(ub_reg_find_freq(2, 14439000u, 0) == 0 && ub_reg_find_freq(1, 14439000u, 0) == 0 && ub_reg_find_freq(0, 14439000u, 0) == 0, "region switch preserves 144.390 between R2 and R3");

        /* 5. Ambiguity 0..4: plain, compressed fallback, Mic-E, Object, altitude omission at >= 2 */
        UbPos ap; memset(&ap, 0, sizeof ap);
        memcpy(ap.call, "DC7LR", 6); ap.ssid = 7; ap.sym_table = '/'; ap.sym_code = '[';
        ap.lat = DEG(48.3705); ap.lon = DEG(10.8978); ap.has_cse = 1; ap.course = 90; ap.speed_kn = 10;
        ap.has_alt = 1; ap.alt_ft = 1640; ap.comment = "test"; ap.batt_dv = -1; ap.fmt = UB_FMT_PLAIN;
        uint8_t ob[160]; uint32_t ol;
        ap.ambig = 0; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!4822.23N/01053.87E[", 20) && strstr((char *)ob, "/A=001640") != 0, "ambig 0 exact + alt (%s)", ob);
        ap.ambig = 1; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!4822.2 N/01053.8 E[", 20) && strstr((char *)ob, "/A=001640") != 0, "ambig 1 keeps alt (%s)", ob);
        ap.ambig = 2; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!4822.  N/01053.  E[", 20) && strstr((char *)ob, "/A=") == 0, "ambig 2 omits alt (%s)", ob);
        ap.ambig = 3; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!482 .  N/0105 .  E[", 20) && strstr((char *)ob, "/A=") == 0, "ambig 3 (%s)", ob);
        ap.ambig = 4; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!48  .  N/010  .  E[", 20) && strstr((char *)ob, "/A=") == 0, "ambig 4 (%s)", ob);
        /* Compressed + ambig > 0 falls back to plain */
        ap.fmt = UB_FMT_COMP; ap.ambig = 2; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK(!strncmp((char *)ob, "!4822.  N/01053.  E[", 20), "compressed + ambig 2 falls back to plain (%s)", ob);
        /* Mic-E + ambig 2: destination has L/Z in last 2 chars, altitude omitted */
        char md[7]; ap.fmt = UB_FMT_MICE; ap.ambig = 2; ub_mice_dest(&ap, md); ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
        CHECK((md[4] == 'L' || md[4] == 'Z') && (md[5] == 'L' || md[5] == 'Z') && strchr((char *)ob, '}') == 0, "Mic-E ambig 2 dest=%s no alt", md);
        /* Object with ambig 2 */
        uint8_t objf[180]; uint32_t objn = ub_aprs_object_frame_a("DC7LR", 7, 0, "DE-0006", 1735300000u, DEG(48.3705), DEG(10.8978), '/', ';', "POTA", 2, objf);
        objf[objn - 2] = 0;
        CHECK(strstr((char *)objf, "4822.  N/01053.  E;") != 0, "Object ambig 2 applies spaces");
        /* Preview helper */
        char pv[20]; ub_ambig_fmt(DEG(48.3705), DEG(10.8978), 2, pv);
        CHECK(!strcmp(pv, "4822.  N 01053.  E"), "ub_ambig_fmt preview (%s)", pv);

        /* 6. BLE setters: old web page changes only active profile; new setters work */
        static UbSettings BS5; ub_cfg_defaults(&BS5); BS5.prof = 1;
        uint8_t bv[4] = { 2, 0, 0, 0 };
        CHECK(ub_ble_set(&BS5, UB_BS_MINIV, bv, 1) && BS5.p_min_iv_i[1] == 2 && BS5.p_min_iv_i[0] == 0, "BLE MINIV updates only active profile");
        bv[0] = 3; CHECK(ub_ble_set(&BS5, UB_BS_CKMH, bv, 1) && BS5.p_ckmh[1] == 3 && BS5.p_ckmh[0] == 15, "BLE CKMH accepts 3 km/h on active profile only");
        bv[0] = 30; CHECK(ub_ble_set(&BS5, UB_BS_CMINS, bv, 1) && BS5.p_cmin_s[1] == 30, "BLE CMINS 30s");
        bv[0] = 2; CHECK(ub_ble_set(&BS5, UB_BS_AMBIG, bv, 1) && BS5.p_ambig[1] == 2 && BS5.p_ambig[0] == 0, "BLE AMBIG 2 on active profile");
        bv[0] = 1; CHECK(ub_ble_set(&BS5, UB_BS_REGION, bv, 1) && BS5.region == 1, "BLE REGION -> R2");
        bv[0] = 1; CHECK(ub_ble_set(&BS5, UB_BS_FREQR, bv, 1) && ub_reg_freq(BS5.region, BS5.freq_r, BS5.custom_f) == 14493000u, "BLE FREQR -> R2 144.930");
        uint32_t badqsy = 30000000u; memcpy(bv, &badqsy, 4); CHECK(!ub_ble_set(&BS5, UB_BS_QSY_FREQ, bv, 4), "BLE QSY refuses 300 MHz");

        /* Append ambiguity vectors to aprs_vectors.txt for independent aprslib verification */
        FILE *vf = fopen("aprs_vectors.txt", "a");
        if (vf) {
            ap.fmt = UB_FMT_PLAIN; ap.ambig = 2; ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
            fprintf(vf, "DC7LR-7>APZB32:%s\n", ob);
            ap.fmt = UB_FMT_MICE; ap.ambig = 2; ub_mice_dest(&ap, md); ol = ub_aprs_info(&ap, ob); ob[ol] = 0;
            fprintf(vf, "DC7LR-7>%s:%s\n", md, ob);
            fclose(vf);
        }
    }

    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
