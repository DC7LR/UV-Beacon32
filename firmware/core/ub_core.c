/* UV-Beacon32 portable core. GPL-3.0-or-later. See ub_core.h. */
#include "ub_core.h"

/* ================= math ================= */
float ub_sqrtf(float x)
{
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t u; } v = { x };
    v.u = (v.u >> 1) + 0x1FC00000u;          /* first guess */
    float r = v.f;
    for (int i = 0; i < 4; i++) r = 0.5f * (r + x / r);
    return r;
}
static float wrap_pi(float x)
{
    const float tp = 2.0f * UB_PI;
    int32_t k = (int32_t)(x / tp);
    x -= (float)k * tp;
    if (x > UB_PI) x -= tp;
    if (x < -UB_PI) x += tp;
    return x;
}
float ub_sinf(float x)
{
    x = wrap_pi(x);
    if (x > UB_PI / 2) x = UB_PI - x;
    else if (x < -UB_PI / 2) x = -UB_PI - x;
    float x2 = x * x;                         /* Taylor to x^11 on [-pi/2, pi/2]: error < 1e-6 */
    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f * (1.0f - x2 / 110.0f)))));
}
float ub_cosf(float x) { return ub_sinf(x + UB_PI / 2); }
static float atan01(float z)                  /* |z| <= 1 */
{
    float z2 = z * z;                         /* minimax-style polynomial, error ~1e-5 rad */
    return z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f + z2 * (-0.11643287f + z2 * (0.05265332f + z2 * -0.01172120f)))));
}
float ub_atan2f(float y, float x)
{
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    if (ay <= ax) a = atan01(ay / ax); else a = UB_PI / 2 - atan01(ax / ay);
    if (x < 0) a = UB_PI - a;
    return y < 0 ? -a : a;
}
float ub_asinf(float x)
{
    if (x >= 1.0f) return UB_PI / 2;
    if (x <= -1.0f) return -UB_PI / 2;
    return ub_atan2f(x, ub_sqrtf(1.0f - x * x));
}

/* ================= geo ================= */
static float u2rad(int32_t u) { return (float)u * (UB_DEG / (float)UB_U_PER_DEG); }
uint32_t ub_dist_m(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    float dl = u2rad(lat2 - lat1), dn = u2rad(lon2 - lon1);  /* differences taken in integers: exact */
    float s1 = ub_sinf(dl * 0.5f), s2 = ub_sinf(dn * 0.5f);
    float a = s1 * s1 + ub_cosf(u2rad(lat1)) * ub_cosf(u2rad(lat2)) * s2 * s2;
    float c = 2.0f * ub_atan2f(ub_sqrtf(a), ub_sqrtf(1.0f - a));
    return (uint32_t)(6371008.8f * c + 0.5f);
}
uint32_t ub_bearing(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    float p1 = u2rad(lat1), p2 = u2rad(lat2), dn = u2rad(lon2 - lon1);
    float y = ub_sinf(dn) * ub_cosf(p2);
    float x = ub_cosf(p1) * ub_sinf(p2) - ub_sinf(p1) * ub_cosf(p2) * ub_cosf(dn);
    float b = ub_atan2f(y, x) / UB_DEG;
    if (b < 0) b += 360.0f;
    uint32_t r = (uint32_t)(b + 0.5f);
    return r >= 360u ? r - 360u : r;
}
uint32_t ub_arrow8(uint32_t bearing, uint32_t heading)
{
    uint32_t rel = (bearing + 360u - heading % 360u) % 360u;
    return ((rel + 22u) / 45u) & 7u;
}
void ub_to_grid(int32_t lat, int32_t lon, char o[7])
{
    /* work in 1/10000 minutes, shifted positive: lon + 180 deg, lat + 90 deg */
    uint32_t x = (uint32_t)(lon + 180 * UB_U_PER_DEG), y = (uint32_t)(lat + 90 * UB_U_PER_DEG);
    if (x >= 360u * UB_U_PER_DEG) x = 360u * UB_U_PER_DEG - 1u;
    if (y >= 180u * UB_U_PER_DEG) y = 180u * UB_U_PER_DEG - 1u;
    o[0] = (char)('A' + x / (20u * UB_U_PER_DEG)); x %= 20u * UB_U_PER_DEG;
    o[1] = (char)('A' + y / (10u * UB_U_PER_DEG)); y %= 10u * UB_U_PER_DEG;
    o[2] = (char)('0' + x / (2u * UB_U_PER_DEG)); x %= 2u * UB_U_PER_DEG;
    o[3] = (char)('0' + y / UB_U_PER_DEG); y %= UB_U_PER_DEG;
    o[4] = (char)('A' + x / 50000u);          /* 5 minutes of longitude */
    o[5] = (char)('A' + y / 25000u);          /* 2.5 minutes of latitude */
    o[6] = 0;
}
void ub_to_grid10(int32_t lat, int32_t lon, char o[11])
{
    uint32_t x = (uint32_t)(lon + 180 * UB_U_PER_DEG), y = (uint32_t)(lat + 90 * UB_U_PER_DEG);
    if (x >= 360u * UB_U_PER_DEG) x = 360u * UB_U_PER_DEG - 1u;
    if (y >= 180u * UB_U_PER_DEG) y = 180u * UB_U_PER_DEG - 1u;
    ub_to_grid(lat, lon, o);
    x %= 50000u; y %= 25000u;                 /* inside the 6-character square */
    o[6] = (char)('0' + x / 5000u); x %= 5000u;
    o[7] = (char)('0' + y / 2500u); y %= 2500u;
    o[8] = (char)('A' + x * 24u / 5000u);
    o[9] = (char)('A' + y * 24u / 2500u);
    o[10] = 0;
}
int32_t ub_alt_smooth(int32_t *f, int32_t alt)   /* time constant ~16 one-second steps: GPS height wanders by tens of metres */
{
    int32_t d = alt * 16 - *f;
    if (*f == UB_ALT_START) *f = alt * 16; else *f += d / 16 + (d > 0 ? 1 : d < 0 ? -1 : 0);   /* +-1: always settles */
    return (*f + (*f >= 0 ? 8 : -8)) / 16;
}
int ub_from_grid(const char *g, int32_t *lat, int32_t *lon)
{
    char c[6];
    for (int i = 0; i < 6; i++) { char ch = g[i]; if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32); c[i] = ch; if (!ch) return 0; }
    if (c[0] < 'A' || c[0] > 'R' || c[1] < 'A' || c[1] > 'R' || c[2] < '0' || c[2] > '9' || c[3] < '0' || c[3] > '9'
        || c[4] < 'A' || c[4] > 'X' || c[5] < 'A' || c[5] > 'X') return 0;
    int32_t x = (c[0] - 'A') * 20 * UB_U_PER_DEG + (c[2] - '0') * 2 * UB_U_PER_DEG + (c[4] - 'A') * 50000 + 25000;
    int32_t y = (c[1] - 'A') * 10 * UB_U_PER_DEG + (c[3] - '0') * UB_U_PER_DEG + (c[5] - 'A') * 25000 + 12500;
    *lon = x - 180 * UB_U_PER_DEG;
    *lat = y - 90 * UB_U_PER_DEG;
    return 1;
}

/* ================= time ================= */
void ub_civil(uint32_t t, uint32_t *y, uint32_t *mo, uint32_t *d, uint32_t *h, uint32_t *mi, uint32_t *s, uint32_t *wd)
{
    uint32_t days = t / 86400u, r = t % 86400u;
    *h = r / 3600u; *mi = (r / 60u) % 60u; *s = r % 60u;
    *wd = (days + 4u) % 7u;                   /* 1970-01-01 was a Thursday; 0 = Sunday */
    uint32_t z = days + 719468u, era = z / 146097u, doe = z - era * 146097u;
    uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u), mp = (5u * doy + 2u) / 153u;
    *d = doy - (153u * mp + 2u) / 5u + 1u;
    *mo = mp < 10u ? mp + 3u : mp - 9u;
    *y = yoe + era * 400u + (*mo <= 2u);
}
uint32_t ub_unix(uint32_t y, uint32_t m, uint32_t d, uint32_t h, uint32_t mi, uint32_t s)
{
    y -= m <= 2u;
    uint32_t era = y / 400u, yoe = y - era * 400u;
    uint32_t doy = (153u * (m > 2u ? m - 3u : m + 9u) + 2u) / 5u + d - 1u;
    uint32_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (era * 146097u + doe - 719468u) * 86400u + h * 3600u + mi * 60u + s;
}

/* ================= Auto-Sun (NOAA low-precision solar position) ================= */
float ub_sun_elev(uint32_t ut, int32_t lat, int32_t lon)
{
    float n = (float)((int32_t)(ut - 946728000u)) / 86400.0f;   /* days since J2000.0 (2000-01-01 12:00 UTC) */
    float L = 280.460f + 0.9856474f * n, g = 357.528f + 0.9856003f * n;
    L -= 360.0f * (float)(int32_t)(L / 360.0f); g -= 360.0f * (float)(int32_t)(g / 360.0f);
    float lam = (L + 1.915f * ub_sinf(g * UB_DEG) + 0.020f * ub_sinf(2.0f * g * UB_DEG)) * UB_DEG;
    float eps = (23.439f - 0.0000004f * n) * UB_DEG;
    float ra = ub_atan2f(ub_cosf(eps) * ub_sinf(lam), ub_cosf(lam));
    float dec = ub_asinf(ub_sinf(eps) * ub_sinf(lam));
    float gmst = 18.697374558f + 24.06570982441908f * n;          /* hours */
    gmst -= 24.0f * (float)(int32_t)(gmst / 24.0f);
    float lst = gmst * 15.0f * UB_DEG + u2rad(lon);
    float ha = lst - ra;
    float p = u2rad(lat);
    float se = ub_sinf(p) * ub_sinf(dec) + ub_cosf(p) * ub_cosf(dec) * ub_cosf(ha);
    return ub_asinf(se) / UB_DEG;
}
int ub_is_day(uint32_t ut, int32_t lat, int32_t lon, int was_day)
{
    float e = ub_sun_elev(ut, lat, lon);
    return was_day ? e > -1.833f : e > 0.167f;
}

/* Sunrise / sunset of the local day that contains utc_now: coarse scan of ub_sun_elev every 30 min over the local
 * day (49 samples), then bisection (10 steps, < 2 s) on every -0.833 degree crossing. A 30 min step cannot jump
 * over a whole day or night arc (the shortest ones near the polar circles last hours). No tables, a few floats. */
#define UB_SUN_H (-0.833f)
static uint32_t sun_cross(uint32_t ta, uint32_t tb, int32_t lat, int32_t lon)   /* ta below, tb at/above the horizon or vice versa */
{
    int a_up = ub_sun_elev(ta, lat, lon) >= UB_SUN_H;
    for (int i = 0; i < 10; i++) {
        uint32_t tm = ta + (tb - ta) / 2u;
        if ((ub_sun_elev(tm, lat, lon) >= UB_SUN_H) == a_up) ta = tm; else tb = tm;
    }
    return tb;
}
static uint16_t sun_local_min(uint32_t tc, uint32_t day0_utc)   /* crossing -> local minutes, rounded */
{
    int32_t m = ((int32_t)(tc - day0_utc) + 30) / 60;
    if (m < 0) m = 0;
    if (m > 1439) m = 1439;
    return (uint16_t)m;
}
int ub_sun_times(uint32_t utc_now, int32_t tz_sec, int32_t lat, int32_t lon, uint16_t *rise_min, uint16_t *set_min)
{
    uint16_t rise = UB_SUN_NONE, set = UB_SUN_NONE;
    int32_t loc = (int32_t)utc_now + tz_sec, day0;
    uint32_t d0, ta;
    int prev_up;
    *rise_min = *set_min = UB_SUN_NONE;
    if (!utc_now || loc <= 0) return 0;                 /* no valid UTC time */
    day0 = loc - loc % 86400;                           /* local midnight, as a local timestamp */
    if (day0 - tz_sec < 0) return 0;
    d0 = (uint32_t)(day0 - tz_sec);                     /* the same instant in UTC */
    ta = d0;
    prev_up = ub_sun_elev(ta, lat, lon) >= UB_SUN_H;
    for (uint32_t k = 1; k <= 48u; k++) {
        uint32_t tb = d0 + k * 1800u;
        int up = ub_sun_elev(tb, lat, lon) >= UB_SUN_H;
        if (up != prev_up) {
            uint16_t m = sun_local_min(sun_cross(ta, tb, lat, lon), d0);
            if (up) { if (rise == UB_SUN_NONE) rise = m; }
            else if (set == UB_SUN_NONE) set = m;
        }
        ta = tb; prev_up = up;
    }
    *rise_min = rise; *set_min = set;
    return rise != UB_SUN_NONE && set != UB_SUN_NONE;
}

/* ================= APRS / AX.25 ================= */
uint16_t ub_fcs(const uint8_t *p, uint32_t n)
{
    uint32_t crc = 0xFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (uint32_t k = 0; k < 8; k++) crc = (crc & 1u) ? (crc >> 1) ^ 0x8408u : crc >> 1;
    }
    return (uint16_t)(crc ^ 0xFFFFu);
}
int ub_call_valid(const char *c)
{
    uint32_t n = 0, digit = 0, alpha = 0;
    for (; c[n]; n++) {
        if (c[n] >= '0' && c[n] <= '9') digit = 1;
        else if (c[n] >= 'A' && c[n] <= 'Z') alpha = 1;
        else return 0;
    }
    if (n < 3 || n > 6 || !digit || !alpha) return 0;
    const char *nc = "N0CALL";
    for (n = 0; nc[n] && c[n] == nc[n]; n++) ;
    return !(n == 6 && !c[6]);
}
static uint32_t put_addr(uint8_t *f, const char *c, uint32_t ssid, uint32_t last, uint32_t hbit)
{
    uint32_t i = 0;
    for (; i < 6 && c[i]; i++) f[i] = (uint8_t)(c[i] << 1);
    for (; i < 6; i++) f[i] = ' ' << 1;
    f[6] = (uint8_t)(0x60u | ((ssid & 15u) << 1) | (last ? 1u : 0u) | (hbit ? 0x80u : 0u));
    return 7;
}
static uint32_t dig(uint8_t *o, uint32_t v, uint32_t n)   /* n digits, zero padded */
{
    for (uint32_t i = n; i--;) { o[i] = (uint8_t)('0' + v % 10u); v /= 10u; }
    return n;
}
static uint32_t info_comp(const UbPos *p, uint8_t *o);
static uint32_t info_mice(const UbPos *p, uint8_t *o);
uint32_t ub_aprs_info(const UbPos *p, uint8_t *o)
{
    if (p->fmt == UB_FMT_COMP) return info_comp(p, o);
    if (p->fmt == UB_FMT_MICE) return info_mice(p, o);
  {
    uint32_t n = 0, lat = (uint32_t)(p->lat < 0 ? -p->lat : p->lat), lon = (uint32_t)(p->lon < 0 ? -p->lon : p->lon);
    uint32_t hl = (lat + 50u) / 100u, hn = (lon + 50u) / 100u;      /* hundredths of a minute, rounded */
    o[n++] = '!';
    n += dig(o + n, hl / 6000u, 2); n += dig(o + n, (hl % 6000u) / 100u, 2); o[n++] = '.'; n += dig(o + n, hl % 100u, 2);
    o[n++] = p->lat < 0 ? 'S' : 'N';
    o[n++] = (uint8_t)p->sym_table;
    n += dig(o + n, hn / 6000u, 3); n += dig(o + n, (hn % 6000u) / 100u, 2); o[n++] = '.'; n += dig(o + n, hn % 100u, 2);
    o[n++] = p->lon < 0 ? 'W' : 'E';
    o[n++] = (uint8_t)p->sym_code;
    if (p->has_cse) {
        uint32_t c = p->course % 360u; if (!c) c = 360u;          /* APRS: 360 = north, 000 = unknown */
        n += dig(o + n, c, 3); o[n++] = '/'; n += dig(o + n, p->speed_kn > 999u ? 999u : p->speed_kn, 3);
    }
    if (p->has_alt) {
        int32_t a = p->alt_ft;
        o[n++] = '/'; o[n++] = 'A'; o[n++] = '=';
        if (a < 0) { o[n++] = '-'; n += dig(o + n, (uint32_t)(-a > 99999 ? 99999 : -a), 5); }
        else n += dig(o + n, (uint32_t)(a > 999999 ? 999999 : a), 6);
    }
    if (p->comment) for (const char *c = p->comment; *c && n < 80; c++) o[n++] = (uint8_t)*c;
    if (p->batt_dv >= 0) {
        o[n++] = ' ';
        if (p->batt_dv >= 100) o[n++] = (uint8_t)('0' + p->batt_dv / 100);
        o[n++] = (uint8_t)('0' + (p->batt_dv / 10) % 10); o[n++] = '.'; o[n++] = (uint8_t)('0' + p->batt_dv % 10); o[n++] = 'V';
    }
    return n;
  }
}
uint32_t ub_ax25_frame(const UbPos *p, uint8_t *f)
{
    uint32_t n = 0, np = p->path == 0 ? 2u : p->path == 3 ? 0u : 1u;
    { char md[7]; if (p->fmt == UB_FMT_MICE) ub_mice_dest(p, md); n += put_addr(f + n, p->fmt == UB_FMT_MICE ? md : "APZB32", 0, 0, 0); }
    n += put_addr(f + n, p->call, p->ssid, np == 0, 0);
    if (p->path == 0 || p->path == 1) n += put_addr(f + n, "WIDE1", 1, np == 1, 0);
    if (p->path == 0) n += put_addr(f + n, "WIDE2", 1, 1, 0);
    if (p->path == 2) n += put_addr(f + n, "WIDE2", 1, 1, 0);
    f[n++] = 0x03; f[n++] = 0xF0;
    n += ub_aprs_info(p, f + n);
    uint16_t c = ub_fcs(f, n);
    f[n++] = (uint8_t)c; f[n++] = (uint8_t)(c >> 8);
    return n;
}
static void hbit(UbHdlc *h, uint32_t b)
{
    if (!b) h->tone ^= 1u;                    /* NRZI: 0 = change tone, 1 = keep */
    h->emit(h->ctx, h->tone);
    h->bits++;
}
void ub_hdlc_byte(UbHdlc *h, uint32_t v, uint32_t stuff)
{
    for (uint32_t i = 0; i < 8; i++, v >>= 1) {
        hbit(h, v & 1u);
        if (!stuff) h->ones = 0;
        else if (v & 1u) { if (++h->ones == 5u) { hbit(h, 0); h->ones = 0; } }
        else h->ones = 0;
    }
}
void ub_hdlc_send(UbHdlc *h, const uint8_t *f, uint32_t n, uint32_t hf, uint32_t tf)
{
    h->ones = 0;
    for (uint32_t i = 0; i < hf; i++) ub_hdlc_byte(h, 0x7E, 0);
    for (uint32_t i = 0; i < n; i++) ub_hdlc_byte(h, f[i], 1);
    for (uint32_t i = 0; i < tf; i++) ub_hdlc_byte(h, 0x7E, 0);
}

/* ================= Smart Beaconing ================= */
int ub_in_zone(const UbZone *z, int32_t lat, int32_t lon)
{
    return z->radius_m && ub_dist_m(z->lat, z->lon, lat, lon) <= z->radius_m;
}
int ub_beacon_decide(const UbBeaconCfg *c, const UbBeaconState *s, uint32_t now, int32_t lat, int32_t lon,
                     uint32_t kmh, uint32_t course, const UbZone *zones, uint32_t nz)
{
    for (uint32_t i = 0; i < nz; i++)
        if (ub_in_zone(&zones[i], lat, lon)) return UB_B_QUIET;
    if (!s->have) return UB_B_FIRST;
    uint32_t el = now - s->last_t, wait = el < c->min_iv_s;
    if (!wait && ub_dist_m(s->lat, s->lon, lat, lon) >= c->radius_m) return UB_B_DIST;
    if (c->corner_deg && kmh >= c->corner_kmh && (!wait || el >= UB_CORNER_MIN_S)) {   /* v0.46: corners have their own short hold-off */
        uint32_t d = (course + 360u - s->course % 360u) % 360u;
        if (d > 180u) d = 360u - d;
        if (d >= c->corner_deg) return UB_B_CORNER;
    }
    if (wait) return UB_B_WAIT;
    if (c->standstill_s && el >= c->standstill_s) return UB_B_STAND;
    return UB_B_NONE;
}
void ub_beacon_sent(UbBeaconState *s, uint32_t now, int32_t lat, int32_t lon, uint32_t course)
{
    s->last_t = now; s->lat = lat; s->lon = lon; s->course = course; s->have = 1;
}

/* ================= trip ================= */
void ub_trip_reset(UbTrip *t, uint32_t utc)
{
    uint8_t *p = (uint8_t *)t;
    for (uint32_t i = 0; i < sizeof *t; i++) p[i] = 0;
    t->start_utc = utc;
}
uint32_t ub_trip_update(UbTrip *t, int32_t lat, int32_t lon, int fix, uint32_t kmh10, int has_alt, int32_t alt)
{
    uint32_t add = 0;
    t->active_s++;
    if (!fix) return 0;
    if (kmh10 >= 20u) t->moving_s++;                   /* moving: 2 km/h and faster */
    if (kmh10 > t->max_kmh10 && kmh10 < 3000u) t->max_kmh10 = (uint16_t)kmh10;
    if (!t->has_anc) { t->anc_lat = lat; t->anc_lon = lon; t->has_anc = 1; }
    else {
        uint32_t d = ub_dist_m(t->anc_lat, t->anc_lon, lat, lon);
        if (d >= 15u && (kmh10 >= 30u || (kmh10 >= 15u && d >= 60u))) {   /* drift filter (v0.45: no distance below 1.5 km/h, 3 km/h for short steps) */
            add = d; t->dist_m += d; t->anc_lat = lat; t->anc_lon = lon;
        }
    }
    if (has_alt) {
        if (!t->has_alt) { t->alt_ref = (int16_t)alt; t->alt_min = t->alt_max = (int16_t)alt; t->has_alt = 1; }
        if (alt < t->alt_min) t->alt_min = (int16_t)alt;
        if (alt > t->alt_max) t->alt_max = (int16_t)alt;
        if (alt - t->alt_ref >= UB_ALT_HYST) { t->gain_m = (uint16_t)(t->gain_m + (alt - t->alt_ref)); t->alt_ref = (int16_t)alt; }
        else if (t->alt_ref - alt >= UB_ALT_HYST) { t->loss_m = (uint16_t)(t->loss_m + (t->alt_ref - alt)); t->alt_ref = (int16_t)alt; }
    }
    return add;
}
uint32_t ub_trip_avg_kmh10(const UbTrip *t)
{
    return t->moving_s ? (uint32_t)(((uint64_t)t->dist_m * 36u) / t->moving_s) : 0u;
}

/* ================= flash ================= */
uint16_t ub_crc16x(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0;
    while (n--) {
        c ^= (uint32_t)*p++ << 8;
        for (uint32_t i = 0; i < 8; i++) c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
    }
    return (uint16_t)c;
}
int ub_fl_erase(const UbFlash *f, uint32_t a)
{
    if (a < UB_FLASH_MIN || a >= UB_FLASH_END || (a & (UB_SECTOR - 1u))) return 0;
    return f->erase(f->ctx, a);
}
int ub_fl_write(const UbFlash *f, uint32_t a, const uint8_t *d, uint32_t n)
{
    if (a < UB_FLASH_MIN || a + n > UB_FLASH_END || a + n < a) return 0;
    while (n) {
        uint32_t k = 256u - (a & 255u);
        if (k > n) k = n;
        if (!f->prog(f->ctx, a, d, k)) return 0;
        a += k; d += k; n -= k;
    }
    return 1;
}
static int j_rec_ok(const UbFlash *f, const UbJournal *j, uint32_t a, uint32_t *seq, uint32_t len)
{
    uint8_t h[UB_J_HEAD];
    f->read(f->ctx, a, h, UB_J_HEAD);
    uint32_t m = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24;
    uint32_t l = h[10] | h[11] << 8;
    if (m != j->magic || (h[8] | h[9] << 8) != j->ver || l != len || l + UB_J_HEAD + 2u > j->rec) return 0;
    *seq = h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24;
    uint8_t b[64];                                       /* CRC over header + payload, in chunks */
    uint32_t c = 0, off = 0, tot = UB_J_HEAD + l;
    while (off < tot) {
        uint32_t k = tot - off > 64u ? 64u : tot - off;
        f->read(f->ctx, a + off, b, k);
        for (uint32_t i = 0; i < k; i++) {
            c ^= (uint32_t)b[i] << 8;
            for (uint32_t q = 0; q < 8; q++) c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
        }
        off += k;
    }
    f->read(f->ctx, a + tot, b, 2);
    return (uint16_t)c == (uint16_t)(b[0] | b[1] << 8);
}
static uint32_t j_slots(const UbJournal *j) { return j->sectors * (UB_SECTOR / j->rec); }
int ub_j_load(const UbFlash *f, UbJournal *j, void *payload, uint32_t len)
{
    uint32_t best = 0, bslot = 0, seq;
    j->found = 0;
    for (uint32_t s = 0; s < j_slots(j); s++)
        if (j_rec_ok(f, j, j->base + s * j->rec, &seq, len) && (!j->found || (int32_t)(seq - best) > 0)) {
            best = seq; bslot = s; j->found = 1;
        }
    j->seq = j->found ? best : 0;
    j->slot = bslot;
    if (j->found && payload) f->read(f->ctx, j->base + bslot * j->rec + UB_J_HEAD, (uint8_t *)payload, len);
    return j->found;
}
int ub_j_save(const UbFlash *f, UbJournal *j, const void *payload, uint32_t len)
{
    uint32_t slot = j->found ? (j->slot + 1u) % j_slots(j) : 0u, a = j->base + slot * j->rec;
    uint8_t h[UB_J_HEAD + 2];
    if (len + UB_J_HEAD + 2u > j->rec) return 0;
    if (!(a & (UB_SECTOR - 1u)) || !j->found) {          /* entering a sector: wipe it (older copies live in the other) */
        if (!ub_fl_erase(f, a & ~(UB_SECTOR - 1u))) return 0;
    }
    uint32_t seq = j->found ? j->seq + 1u : 1u;
    h[0] = (uint8_t)j->magic; h[1] = (uint8_t)(j->magic >> 8); h[2] = (uint8_t)(j->magic >> 16); h[3] = (uint8_t)(j->magic >> 24);
    h[4] = (uint8_t)seq; h[5] = (uint8_t)(seq >> 8); h[6] = (uint8_t)(seq >> 16); h[7] = (uint8_t)(seq >> 24);
    h[8] = (uint8_t)j->ver; h[9] = (uint8_t)(j->ver >> 8); h[10] = (uint8_t)len; h[11] = (uint8_t)(len >> 8);
    uint16_t c = ub_crc16x(h, UB_J_HEAD);
    {   /* continue the CRC over the payload */
        uint32_t cc = c; const uint8_t *p = (const uint8_t *)payload;
        for (uint32_t i = 0; i < len; i++) {
            cc ^= (uint32_t)p[i] << 8;
            for (uint32_t q = 0; q < 8; q++) cc = (cc & 0x8000u) ? ((cc << 1) ^ 0x1021u) : (cc << 1);
        }
        c = (uint16_t)cc;
    }
    if (!ub_fl_write(f, a + UB_J_HEAD, (const uint8_t *)payload, len)) return 0;
    h[12] = (uint8_t)c; h[13] = (uint8_t)(c >> 8);
    if (!ub_fl_write(f, a + UB_J_HEAD + len, h + 12, 2)) return 0;
    if (!ub_fl_write(f, a, h, UB_J_HEAD)) return 0;      /* head last: a cut write leaves no valid record */
    j->seq = seq; j->slot = slot; j->found = 1;
    return 1;
}
uint32_t ub_j_count(const UbFlash *f, const UbJournal *j, uint32_t len)
{
    uint32_t n = 0, seq;
    if (!j->found) return 0;
    for (uint32_t b = 0; b < j_slots(j); b++) {
        uint32_t s = (j->slot + j_slots(j) - b) % j_slots(j);
        if (!j_rec_ok(f, j, j->base + s * j->rec, &seq, len) || seq != j->seq - b) break;
        n++;
    }
    return n;
}
int ub_j_get(const UbFlash *f, const UbJournal *j, uint32_t back, void *payload, uint32_t len)
{
    uint32_t seq, s = (j->slot + j_slots(j) - back % j_slots(j)) % j_slots(j), a = j->base + s * j->rec;
    if (!j->found || back >= j_slots(j) || !j_rec_ok(f, j, a, &seq, len) || seq != j->seq - back) return 0;
    f->read(f->ctx, a + UB_J_HEAD, (uint8_t *)payload, len);
    return 1;
}

/* GPX ring: every sector starts with {"UBGX", version 1, pad, sector sequence u32, crc16 of the 10 bytes, pad} */
#define GPX_MAGIC 0x58474255u
static int gpx_head(const UbFlash *f, uint32_t s, uint32_t *seq)
{
    uint8_t h[16];
    f->read(f->ctx, UB_GPX_BASE + s * UB_SECTOR, h, 16);
    if ((h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24) != GPX_MAGIC || h[4] != 1u) return 0;
    if (ub_crc16x(h, 12) != (uint16_t)(h[12] | h[13] << 8)) return 0;
    *seq = h[8] | h[9] << 8 | h[10] << 16 | (uint32_t)h[11] << 24;
    return 1;
}
void ub_gpx_scan(const UbFlash *f, UbGpx *g)
{
    uint32_t seq;
    g->any = 0; g->head_sect = 0; g->head_idx = 0; g->sect_seq = 0;
    for (uint32_t s = 0; s < UB_GPX_SECT; s++)
        if (gpx_head(f, s, &seq) && (!g->any || (int32_t)(seq - g->sect_seq) > 0)) { g->any = 1; g->sect_seq = seq; g->head_sect = s; }
    if (!g->any) return;
    uint32_t i = 0;
    for (; i < UB_GPX_PER; i++) {
        uint8_t b[4];
        f->read(f->ctx, UB_GPX_BASE + g->head_sect * UB_SECTOR + 16u + i * 16u, b, 4);
        if (b[0] == 0xFF && b[1] == 0xFF && b[2] == 0xFF && b[3] == 0xFF) break;
    }
    g->head_idx = i;                                     /* next free point in the head sector */
}
static int gpx_open_sector(const UbFlash *f, UbGpx *g, uint32_t s, uint32_t seq)
{
    uint8_t h[16];
    if (!ub_fl_erase(f, UB_GPX_BASE + s * UB_SECTOR)) return 0;
    h[0] = 'U'; h[1] = 'B'; h[2] = 'G'; h[3] = 'X'; h[4] = 1; h[5] = h[6] = h[7] = 0;
    h[8] = (uint8_t)seq; h[9] = (uint8_t)(seq >> 8); h[10] = (uint8_t)(seq >> 16); h[11] = (uint8_t)(seq >> 24);
    uint16_t c = ub_crc16x(h, 12); h[12] = (uint8_t)c; h[13] = (uint8_t)(c >> 8); h[14] = h[15] = 0xFF;
    if (!ub_fl_write(f, UB_GPX_BASE + s * UB_SECTOR, h, 16)) return 0;
    g->any = 1; g->head_sect = s; g->head_idx = 0; g->sect_seq = seq;
    return 1;
}
int ub_gpx_add(const UbFlash *f, UbGpx *g, const UbPoint *p)
{
    if (!g->any) { if (!gpx_open_sector(f, g, 0, 1)) return 0; }
    else if (g->head_idx >= UB_GPX_PER) {
        if (!gpx_open_sector(f, g, (g->head_sect + 1u) % UB_GPX_SECT, g->sect_seq + 1u)) return 0;
    }
    if (!ub_fl_write(f, UB_GPX_BASE + g->head_sect * UB_SECTOR + 16u + g->head_idx * 16u, (const uint8_t *)p, 16)) return 0;
    g->head_idx++;
    return 1;
}
uint32_t ub_gpx_count(const UbFlash *f, const UbGpx *g)
{
    uint32_t n = 0, seq;
    if (!g->any) return 0;
    n = g->head_idx;
    for (uint32_t b = 1; b < UB_GPX_SECT; b++) {
        uint32_t s = (g->head_sect + UB_GPX_SECT - b) % UB_GPX_SECT;
        if (!gpx_head(f, s, &seq) || seq != g->sect_seq - b) break;
        n += UB_GPX_PER;
    }
    return n;
}
int ub_gpx_clear(const UbFlash *f, UbGpx *g)
{
    for (uint32_t s = 0; s < UB_GPX_SECT; s++) {
        uint32_t seq;
        if (gpx_head(f, s, &seq) && !ub_fl_erase(f, UB_GPX_BASE + s * UB_SECTOR)) return 0;
    }
    g->any = 0; g->head_idx = 0; g->head_sect = 0; g->sect_seq = 0;
    return 1;
}
uint32_t ub_utoa(uint32_t v, char *o, uint32_t minw)
{
    char t[11]; uint32_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n < minw) t[n++] = '0';
    for (uint32_t i = 0; i < n; i++) o[i] = t[n - 1u - i];
    o[n] = 0;
    return n;
}
static uint32_t fmt_coord(char *o, int32_t u)         /* decimal degrees, 6 places */
{
    uint32_t n = 0, a;
    if (u < 0) { o[n++] = '-'; a = (uint32_t)-u; } else a = (uint32_t)u;
    uint32_t deg = a / 600000u, frac = (uint32_t)(((uint64_t)(a % 600000u) * 1000000u + 300000u) / 600000u);
    if (frac >= 1000000u) { deg++; frac -= 1000000u; }
    n += ub_utoa(deg, o + n, 1); o[n++] = '.'; n += ub_utoa(frac, o + n, 6);
    return n;
}
static uint32_t cat(char *o, const char *s) { uint32_t n = 0; while (s[n]) { o[n] = s[n]; n++; } return n; }
uint32_t ub_gpx_fmt_point(const UbPoint *p, char *o)
{
    uint32_t n = 0, y, mo, d, h, mi, s, wd;
    n += cat(o + n, "<trkpt lat=\""); n += fmt_coord(o + n, p->lat);
    n += cat(o + n, "\" lon=\""); n += fmt_coord(o + n, p->lon); n += cat(o + n, "\"><ele>");
    if (p->alt_m < 0) { o[n++] = '-'; n += ub_utoa((uint32_t)-p->alt_m, o + n, 1); } else n += ub_utoa((uint32_t)p->alt_m, o + n, 1);
    n += cat(o + n, "</ele><time>");
    ub_civil(p->utc, &y, &mo, &d, &h, &mi, &s, &wd);
    n += ub_utoa(y, o + n, 4); o[n++] = '-'; n += ub_utoa(mo, o + n, 2); o[n++] = '-'; n += ub_utoa(d, o + n, 2); o[n++] = 'T';
    n += ub_utoa(h, o + n, 2); o[n++] = ':'; n += ub_utoa(mi, o + n, 2); o[n++] = ':'; n += ub_utoa(s, o + n, 2);
    n += cat(o + n, "Z</time></trkpt>");
    o[n] = 0;
    return n;
}


/* ======================= v0.2 additions ======================= */
int ub_clip_safe(int32_t *x, int32_t *y, int32_t *w, int32_t *h)
{
    int32_t x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
    if (x0 < UB_SAFE_X) x0 = UB_SAFE_X;
    if (y0 < UB_SAFE_Y) y0 = UB_SAFE_Y;
    if (x1 > UB_SAFE_X + UB_SAFE_W) x1 = UB_SAFE_X + UB_SAFE_W;
    if (y1 > UB_SAFE_Y + UB_SAFE_H) y1 = UB_SAFE_Y + UB_SAFE_H;
    if (x1 <= x0 || y1 <= y0) return 0;
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
    return 1;
}
static const uint16_t sin_t[91] = {
    0, 18, 36, 54, 71, 89, 107, 125, 143, 160, 178, 195, 213, 230, 248, 265, 282, 299, 316, 333, 350, 367, 384, 400, 416, 433,
    449, 465, 481, 496, 512, 527, 543, 558, 573, 587, 602, 616, 630, 644, 658, 672, 685, 698, 711, 724, 737, 749, 761, 773, 784,
    796, 807, 818, 828, 839, 849, 859, 868, 878, 887, 896, 904, 912, 920, 928, 935, 943, 949, 956, 962, 968, 974, 979, 984, 989,
    994, 998, 1002, 1005, 1008, 1011, 1014, 1016, 1018, 1020, 1022, 1023, 1023, 1024, 1024 };
int32_t ub_isin(int32_t d)
{
    while (d < 0) d += 360;
    while (d >= 360) d -= 360;
    if (d <= 90) return sin_t[d];
    if (d <= 180) return sin_t[180 - d];
    if (d <= 270) return -(int32_t)sin_t[d - 180];
    return -(int32_t)sin_t[360 - d];
}
int32_t ub_icos(int32_t d) { return ub_isin(d + 90); }
static int32_t rd1024(int32_t v) { return v >= 0 ? (v + 512) >> 10 : -((-v + 512) >> 10); }
void ub_polar(int32_t deg, int32_t r, int32_t *dx, int32_t *dy) { *dx = rd1024(r * ub_isin(deg)); *dy = -rd1024(r * ub_icos(deg)); }
int ub_heading_valid(int fix, int valid, uint32_t kmh10) { return fix && valid && kmh10 >= 20u; }
const char *ub_card16(uint32_t deg)
{
    static const char n[16][4] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" };
    while (deg >= 360u) deg -= 360u;
    return n[((deg * 2u + 22u) / 45u) & 15u];
}
void ub_fmt_deg3(int valid, uint32_t deg, char out[4])
{
    if (!valid) { out[0] = out[1] = out[2] = '-'; out[3] = 0; return; }
    while (deg >= 360u) deg -= 360u;
    out[0] = (char)('0' + deg / 100u); out[1] = (char)('0' + (deg / 10u) % 10u); out[2] = (char)('0' + deg % 10u); out[3] = 0;
}
uint32_t ub_rose_angle(uint32_t mark, uint32_t heading, int heading_up)
{
    uint32_t h = heading_up ? heading % 360u : 0u;
    return (mark % 360u + 360u - h) % 360u;
}
void ub_trip_day_reset(UbTotals *t, uint32_t utc) { ub_trip_reset(&t->trip, utc); }

const char ub_sym_tab[UB_NSYM][3] = { "/>", "/v", "/u", "/k", "/<", "/b", "/[", "/R", "/s", "/O", "/-", "/;" };
const char *const ub_sym_nm[UB_NSYM] = { "Car", "Van", "Truck", "Pickup", "Motorcycle", "Bicycle", "Jogger", "RV/Camper", "Boat", "Balloon", "House", "Portable" };
uint32_t ub_sym_index(char st, char sc)
{
    for (uint32_t i = 0; i < UB_NSYM; i++) if (ub_sym_tab[i][0] == st && ub_sym_tab[i][1] == sc) return i;
    return 0;
}
static void zfill(void *d, uint32_t n) { uint8_t *p = d; while (n--) *p++ = 0; }
void ub_zone_name_set(UbSettings *s, uint32_t zi, const char *src)
{
    char *d = zi < 2u ? s->zname[zi] : s->zname34[(zi - 2u) & 1u]; uint32_t n = 0;
    zfill(d, UB_ZNAME);
    if (zi < 2u) src = "";                                       /* Home / Work keep their fixed names */
    while (*src == ' ') src++;
    for (; *src && n < UB_ZNAME - 1u; src++) d[n++] = (*src >= 32 && *src <= 122) ? *src : '?';
    while (n && d[n - 1u] == ' ') d[--n] = 0;
    if (!n) { const char *def = zi == 0u ? "Home" : zi == 1u ? "Work" : zi == 2u ? "Zone 3" : "Zone 4"; for (n = 0; def[n]; n++) d[n] = def[n]; }
}
const char *ub_zone_name(const UbSettings *s, uint32_t zi) { return zi < 2u ? s->zname[zi] : s->zname34[(zi - 2u) & 1u]; }
UbCfgZone *ub_zone(UbSettings *s, uint32_t zi) { return zi < 2u ? &s->z[zi] : &s->z34[(zi - 2u) & 1u]; }
const uint16_t ub_zone_m[5] = { 0, 250, 500, 1000, 2000 };
uint32_t ub_cfg_zones(const UbSettings *s, UbZone out[UB_NZONES])
{
    for (uint32_t i = 0; i < UB_NZONES; i++) {
        const UbCfgZone *z = ub_zone((UbSettings *)s, i);
        out[i].lat = z->lat; out[i].lon = z->lon; out[i].radius_m = z->set ? ub_zone_m[z->radius_i % 5u] : 0;
    }
    return UB_NZONES;
}
int ub_auto_gate(uint32_t auto_on, uint32_t reason)
{
    return auto_on && (reason == UB_B_FIRST || reason == UB_B_DIST || reason == UB_B_CORNER || reason == UB_B_STAND);
}
void ub_fmt_sats(int gps_on, uint32_t sats, char out[3])
{
    if (!gps_on) { out[0] = out[1] = '-'; out[2] = 0; return; }
    if (sats > 99u) sats = 99u;
    out[0] = (char)('0' + sats / 10u); out[1] = (char)('0' + sats % 10u); out[2] = 0;
}
void ub_lubber(int32_t cx, int32_t cy, int32_t r, int32_t v[6])
{
    v[0] = cx; v[1] = cy - r + 6; v[2] = cx - 7; v[3] = cy - r - 7; v[4] = cx + 7; v[5] = cy - r - 7;
}
void ub_cfg_defaults(UbSettings *s)
{
    static const char *const pn[4] = { "Car", "Bike", "Hike", "POTA" };
    static const uint8_t ps[4] = { 0, 5, 6, 11 }, pr[4] = { 3, 2, 1, 4 }, pss[4] = { 9, 12, 7, 7 };
    zfill(s, sizeof *s);
    { const char *c = "N0CALL"; for (uint32_t k = 0; c[k]; k++) s->call[k] = c[k]; }
    for (uint32_t i = 0; i < 4; i++) {
        UbProfile *p = &s->p[i]; const char *cm = "UV-Beacon32";
        for (uint32_t k = 0; pn[i][k]; k++) p->name[k] = pn[i][k];
        p->st = ub_sym_tab[ps[i]][0]; p->sc = ub_sym_tab[ps[i]][1]; p->ssid = pss[i]; p->radius_i = pr[i]; p->power = 2;
        for (uint32_t k = 0; cm[k]; k++) p->comment[k] = cm[k];
    }
    s->path = 0; s->tel_cse = 1; s->tel_alt = 1; s->min_iv_i = 0; s->stand_i = 2; s->corner_deg = 30; s->corner_kmh = 15;
    s->csma = 1; s->txd_i = 1; s->disp_i = 1; s->bright = 80; s->tz_half = 2; s->lowbatt_dv = 68; s->gpx_on = 1; s->custom_f = 14480000u;
    for (uint32_t i = 0; i < UB_NZONES; i++) ub_zone_name_set(s, i, "");
    s->compass_up = 1; s->auto_beacon = 1; s->cfg_ver = (uint8_t)UB_CFG_VER;
}
int ub_cfg_migrate(UbSettings *s, uint32_t from_ver)
{
    if (from_ver != 1u && from_ver != 2u) return 0;
    if (from_ver == 1u) {
        for (uint32_t i = 0; i < 4; i++) if (s->p[i].st == '/' && s->p[i].sc == '$') s->p[i].sc = ';';  /* v1 "HT" -> Portable */
        for (uint32_t i = 0; i < 2; i++) { s->z[i].pad[0] = s->z[i].pad[1] = 0; if (s->z[i].radius_i > 4u) s->z[i].radius_i = 2; }
        s->compass_up = 1;
    }
    /* v2 -> v3: Home / Work keep position + radius; zones 3 + 4 start Off with default names; auto beacon On */
    zfill(s->z34, sizeof s->z34);
    for (uint32_t i = 0; i < UB_NZONES; i++) ub_zone_name_set(s, i, "");
    s->auto_beacon = 1; s->pad3 = 0; s->cfg_ver = (uint8_t)UB_CFG_VER;
    return 1;
}
int ub_cfg_load(const UbFlash *f, UbJournal *j, UbSettings *s)
{
    static const uint16_t sz[2] = { UB_CFG_V2_SIZE, UB_CFG_V1_SIZE };
    ub_cfg_defaults(s);
    j->ver = (uint16_t)UB_CFG_VER; j->found = 0;
    if (ub_j_load(f, j, s, sizeof *s)) { ub_cfg_sanitize(s); return 3; }
    for (uint32_t v = 2; v >= 1u; v--) {                    /* older records are prefixes of the v3 layout */
        ub_cfg_defaults(s);
        j->ver = (uint16_t)v; j->found = 0;
        if (ub_j_load(f, j, s, sz[2u - v])) {
            ub_cfg_migrate(s, v);
            ub_cfg_sanitize(s);
            j->ver = (uint16_t)UB_CFG_VER;
            ub_j_save(f, j, s, sizeof *s);
            return (int)v;
        }
    }
    j->ver = (uint16_t)UB_CFG_VER;
    ub_cfg_defaults(s);
    return 0;
}

/* ======================= units + long standstill intervals ======================= */
const uint16_t ub_stand_min[UB_NSTAND] = { 0, 15, 30, 60, 120, 240, 360, 480, 600, 720, 1080, 1440 };
void ub_cfg_sanitize(UbSettings *s)
{
    if (s->imperial > 1u) s->imperial = 0;            /* units: 0 Metric (default), 1 Imperial */
    if (s->stand_i >= UB_NSTAND) s->stand_i = 2;      /* 30 min */
    if (s->auto_beacon > 1u) s->auto_beacon = 1;      /* master auto-beacon switch: default On */
    for (uint32_t i = 0; i < 2; i++) {
        if (s->z34[i].radius_i > 4u) s->z34[i].radius_i = 0;
        if (s->z34[i].set > 1u) s->z34[i].set = 0;
    }
    for (uint32_t i = 0; i < UB_NZONES; i++) {         /* fixed names for Home / Work, fallback names for 3 / 4 */
        char t[UB_ZNAME]; const char *n = ub_zone_name(s, i); uint32_t k;
        for (k = 0; k < UB_ZNAME - 1u && n[k]; k++) t[k] = n[k];
        t[k] = 0; ub_zone_name_set(s, i, t);
    }
}
/* ---------------- offline map packs (UBM3) ---------------- */
static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | (rd16(p + 2) << 16); }
uint32_t ub_map_region(uint32_t fw) { return (fw + UB_MAP_PAGE - 1u) & ~(UB_MAP_PAGE - 1u); }
uint32_t ub_map_free(uint32_t fw) { uint32_t r = ub_map_region(fw); return r >= UB_FLASH_BYTES ? 0 : UB_FLASH_BYTES - r; }
uint32_t ub_map_tier(uint32_t n) { return n >= 1u && n <= 4u ? n : 0; }
uint32_t ub_map_budget(uint32_t fw, uint32_t n) { return ub_map_tier(n) ? (ub_map_free(fw) / n) & ~3u : 0; }
int ub_map_parse(const uint8_t *p, uint32_t avail, UbMap *m)
{
    uint32_t len, nl;
    if (avail < UB_MAP_HDR || p[0] != 'U' || p[1] != 'B' || p[2] != 'M' || p[3] != '3' || p[4] != 1u) return 0;
    len = rd32(p + 8); nl = p[7];
    if (len < UB_MAP_HDR + nl * 8u || len > avail || (len & 3u) || !nl || nl > 8u) return 0;
    if (ub_crc16x(p + 16, len - 16u) != rd16(p + 12)) return 0;
    for (uint32_t i = 0; i < nl; i++) if (rd32(p + UB_MAP_HDR + i * 8u + 4u) > len) return 0;
    m->p = p; m->len = len; m->tier = p[5]; m->region = p[6]; m->nlayers = (uint8_t)nl;
    m->step = (uint16_t)rd16(p + 14); m->lat0 = (int32_t)rd32(p + 16); m->lon0 = (int32_t)rd32(p + 20);
    m->w = (uint16_t)rd16(p + 24); m->h = (uint16_t)rd16(p + 26); m->kos = (uint16_t)rd16(p + 28);
    for (uint32_t k = 0; k < 15u; k++) m->name[k] = (char)p[32u + k];
    m->name[15] = 0;
    return m->step != 0;
}
uint32_t ub_map_scan(const uint8_t *base, uint32_t avail, UbMap *out, uint32_t max)
{
    uint32_t n = 0, off = 0;
    while (n < max && off + UB_MAP_HDR <= avail && ub_map_parse(base + off, avail - off, &out[n])) { off += out[n].len; n++; }
    return n;
}
int ub_map_layer(const UbMap *m, uint32_t i, uint32_t *type, uint32_t *count, const uint8_t **data)
{
    const uint8_t *e;
    if (i >= m->nlayers) return 0;
    e = m->p + UB_MAP_HDR + i * 8u;
    *type = e[0]; *count = rd16(e + 2); *data = m->p + rd32(e + 4);
    return 1;
}
const uint8_t *ub_map_line(const uint8_t *p, const uint8_t *end, UbMapPt cb, void *ctx)
{
    uint32_t n; int32_t x, y;
    if (p + 6 > end) return 0;
    n = rd16(p); x = (int16_t)rd16(p + 2); y = (int16_t)rd16(p + 4); p += 6;
    if (n < 2u) return 0;
    cb(ctx, x, y, 1);
    while (--n) {
        if (p + 2 > end) return 0;
        if ((int8_t)p[0] == -128) { if (p + 5 > end) return 0; x += (int16_t)rd16(p + 1); y += (int16_t)rd16(p + 3); p += 5; }
        else { x += (int8_t)p[0]; y += (int8_t)p[1]; p += 2; }
        cb(ctx, x, y, 0);
    }
    return p;
}
const uint8_t *ub_map_place(const uint8_t *p, const uint8_t *end, int32_t *x, int32_t *y, uint32_t *rank, char name[16])
{
    uint32_t n;
    if (p + 6 > end) return 0;
    *x = (int16_t)rd16(p); *y = (int16_t)rd16(p + 2); *rank = p[4]; n = p[5];
    if (n > 15u || p + 6 + n > end) return 0;
    for (uint32_t k = 0; k < n; k++) name[k] = (char)p[6 + k];
    name[n] = 0;
    return p + 6 + n;
}
void ub_map_project(const UbMap *m, int32_t lat, int32_t lon, int32_t *qx, int32_t *qy)
{
    int32_t ux = lon - m->lon0, uy = lat - m->lat0, s = m->step;
    int64_t t = ((int64_t)ux * m->kos) >> 8;            /* ~ x * cos(mid latitude), Q16 */
    uint64_t q = (uint64_t)(t < 0 ? -t : t) / (uint32_t)(s < 0 ? -s : s);   /* v0.46: t / s truncated toward zero, as before, */
    t = (t < 0) != (s < 0) ? -(int64_t)q : (int64_t)q;                       /* with the unsigned 64-bit divide */
    *qx = (int32_t)((t + 128) >> 8);
    *qy = (uy >= 0 ? uy + s / 2 : uy - s / 2) / s;
}
uint32_t ub_ft(uint32_t m) { return (m * 10000u + 1524u) / 3048u; }
uint32_t ub_yd(uint32_t m) { return (m * 10000u + 4572u) / 9144u; }
int32_t ub_alt_conv(int32_t m, int imperial)
{
    if (!imperial) return m;
    return m < 0 ? -(int32_t)ub_ft((uint32_t)-m) : (int32_t)ub_ft((uint32_t)m);
}
uint32_t ub_speed10(uint32_t kmh10, int imperial) { return imperial ? (kmh10 * 62137u + 50000u) / 100000u : kmh10; }
static uint32_t put_s(char *o, uint32_t at, const char *s) { while (*s) o[at++] = *s++; return at; }
static uint32_t put_n(char *o, uint32_t at, uint32_t v, uint32_t w) { char b[12]; uint32_t n = ub_utoa(v, b, w); for (uint32_t i = 0; i < n; i++) o[at++] = b[i]; return at; }
uint32_t ub_dist_fmt(uint32_t m, int imperial, int compact, char *o)
{
    uint32_t at = 0, big, frac;
    if (!imperial) {
        if (m < 1000u) { at = put_n(o, 0, m, 1); at = put_s(o, at, " m"); o[at] = 0; return at; }
        big = m / 1000u; frac = (m % 1000u) / 10u; at = put_s(o, 0, "");
        at = put_n(o, at, big, 1);
        if (!(compact && !frac)) { o[at++] = '.'; at = put_n(o, at, frac, 2); }
        at = put_s(o, at, " km"); o[at] = 0; return at;
    }
    if (m < 30u) { at = put_n(o, 0, ub_ft(m), 1); at = put_s(o, at, " ft"); o[at] = 0; return at; }
    if (m < 1609u) { at = put_n(o, 0, ub_yd(m), 1); at = put_s(o, at, " yd"); o[at] = 0; return at; }
    big = m / 1609u; frac = (m % 1609u) * 100u / 1609u;
    at = put_n(o, 0, big, 1); o[at++] = '.'; at = put_n(o, at, frac, 2); at = put_s(o, at, " mi"); o[at] = 0; (void)compact; return at;
}
const char *ub_alt_unit(int imperial) { return imperial ? "ft" : "m"; }
const char *ub_speed_unit(int imperial) { return imperial ? "mph" : "km/h"; }
uint32_t ub_alt_fmt(int32_t m, int imperial, char *o)
{
    int32_t v = ub_alt_conv(m, imperial); uint32_t at = 0;
    if (v < 0) { o[at++] = '-'; v = -v; }
    at = put_n(o, at, (uint32_t)v, 1); o[at++] = ' '; at = put_s(o, at, ub_alt_unit(imperial)); o[at] = 0; return at;
}
const char *ub_alt_help(int imperial, int line)
{
    static const char *const t[2][2] = { { "Add altitude to beacons.", "Screen: m. APRS /A= is ft." },
                                         { "Add altitude to beacons.", "Screen: ft. APRS /A= is ft." } };
    return t[imperial ? 1 : 0][line ? 1 : 0];
}

/* ---------------- v0.4: map scale bar, label collision, BLE config + OTA checks ---------------- */
uint32_t ub_map_mm_px(uint32_t step, int32_t zm)            /* millimetres on the ground per screen pixel */
{
    if (zm < 1) zm = 1;
    return (uint32_t)(((uint64_t)step * 47411u + (uint32_t)zm / 2u) / (uint32_t)zm);   /* 1 unit = step x 0.1852 m, zm = px/unit x 256 */
}
uint32_t ub_scale_pick(uint32_t mm_px, int imperial, uint32_t maxpx, char *out)
{
    static const uint32_t met[13] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000 };
    static const uint32_t imp_mm[11] = { 15240, 30480, 60960, 152400, 304800, 804672, 1609344, 3218688, 8046720, 16093440, 32186880 };   /* 50,100,200,500,1000 ft, 0.5,1,2,5,10,20 mi */
    static const char *const imp_nm[11] = { "50 ft", "100 ft", "200 ft", "500 ft", "1000 ft", "0.5 mi", "1 mi", "2 mi", "5 mi", "10 mi", "20 mi" };
    uint32_t best = 0, bi = 0, n = imperial ? 11u : 13u;
    if (!mm_px) mm_px = 1;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t mm = imperial ? imp_mm[i] : (uint64_t)met[i] * 1000u;
        uint32_t px = (uint32_t)(mm / mm_px);
        if (px <= maxpx && px >= best) { best = px; bi = i; }
    }
    if (!best) { bi = 0; best = 1; }
    if (imperial) { const char *s = imp_nm[bi]; uint32_t k = 0; while (s[k]) { out[k] = s[k]; k++; } out[k] = 0; }
    else { uint32_t m = met[bi], k; if (m >= 1000u) { k = ub_utoa(m / 1000u, out, 1); out[k++] = ' '; out[k++] = 'k'; out[k++] = 'm'; }
           else { k = ub_utoa(m, out, 1); out[k++] = ' '; out[k++] = 'm'; } out[k] = 0; }
    return best;
}
int ub_lbl_overlap(const UbLbl *a, const UbLbl *b)
{
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}
int ub_lbl_place(UbLbl *box, uint32_t *n, uint32_t max, int32_t x, int32_t y, int32_t w, int32_t h)
{
    UbLbl c; c.x = (int16_t)x; c.y = (int16_t)y; c.w = (int16_t)w; c.h = (int16_t)h;
    if (*n >= max) return 0;
    for (uint32_t i = 0; i < *n; i++) if (ub_lbl_overlap(&c, &box[i])) return 0;
    box[(*n)++] = c; return 1;
}
uint32_t ub_crc32(uint32_t c, const uint8_t *p, uint32_t n)  /* zlib CRC-32 (pass ~0 first, invert at the end) */
{
    while (n--) { c ^= *p++; for (uint32_t k = 0; k < 8u; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return c;
}
int ub_ota_check(uint32_t len, uint32_t batt_dv)              /* WaveX rules: 4 KB..120 KB image, battery >= 7.2 V */
{
    if (len < 4096u || len > UB_FLASH_BYTES) return UB_OTA_LEN;
    if (batt_dv < 72u) return UB_OTA_BATT;
    return UB_OTA_OK;
}

static int txt_ok(const uint8_t *v, uint32_t n, uint32_t max)
{
    if (n > max) return 0;
    for (uint32_t i = 0; i < n; i++) if (v[i] < 0x20u || v[i] > 0x7Eu) return 0;
    return 1;
}
int ub_ble_set(UbSettings *s, uint32_t id, const uint8_t *v, uint32_t n)
{
    UbProfile *p = &s->p[s->prof & 3u];
    switch (id) {
    case UB_BS_CALL: { char c[8]; if (n < 3u || n > 6u || !txt_ok(v, n, 6u)) return 0; for (uint32_t i = 0; i < 8u; i++) c[i] = i < n ? (char)v[i] : 0;
        for (uint32_t i = 0; i < n; i++) if (c[i] >= 'a' && c[i] <= 'z') c[i] = (char)(c[i] - 32);
        if (!ub_call_valid(c)) return 0;
        for (uint32_t i = 0; i < 8u; i++) s->call[i] = c[i];
        return 1; }
    case UB_BS_SSID: if (n != 1u || v[0] > 15u) return 0; p->ssid = v[0]; return 1;
    case UB_BS_FREQ: if (n != 1u || v[0] > 5u) return 0; s->freq_i = v[0]; return 1;
    case UB_BS_CFREQ: { uint32_t f; if (n != 4u) return 0; f = rd32(v);
        if (!((f >= 14400000u && f <= 14800000u) || (f >= 42000000u && f <= 45000000u))) return 0;
        s->custom_f = f; return 1; }
    case UB_BS_AUTOB: if (n != 1u || v[0] > 1u) return 0; s->auto_beacon = v[0]; return 1;
    case UB_BS_SYM: if (n != 1u || v[0] >= UB_NSYM) return 0; p->st = ub_sym_tab[v[0]][0]; p->sc = ub_sym_tab[v[0]][1]; return 1;
    case UB_BS_PROF: if (n != 1u || v[0] > 3u) return 0; s->prof = v[0]; return 1;
    case UB_BS_UNITS: if (n != 1u || v[0] > 1u) return 0; s->imperial = v[0]; return 1;
    case UB_BS_THEME: if (n != 1u || v[0] > 3u) return 0; s->theme = v[0]; return 1;
    case UB_BS_PATH: if (n != 1u || v[0] > 3u) return 0; s->path = v[0]; return 1;
    case UB_BS_POWER: if (n != 1u || v[0] > 4u) return 0; p->power = v[0]; return 1;
    case UB_BS_COMMENT: if (!txt_ok(v, n, 35u)) return 0; for (uint32_t i = 0; i < 36u; i++) p->comment[i] = i < n ? (char)v[i] : 0; return 1;
    case UB_BS_ZONE: {                                     /* zone, radius_i, set, lat(4), lon(4) */
        int32_t la, lo; UbCfgZone *z; if (n != 11u || v[0] > 3u || v[1] > 4u || v[2] > 1u) return 0;
        la = (int32_t)rd32(v + 3); lo = (int32_t)rd32(v + 7);
        if (la <= -54000000 || la >= 54000000 || lo <= -108000000 || lo >= 108000000) return 0;
        z = ub_zone(s, v[0]); z->radius_i = v[1]; z->set = v[2]; z->lat = la; z->lon = lo; return 1; }
    case UB_BS_ZNAME: { char b[UB_ZNAME]; if (n < 1u || (v[0] != 2u && v[0] != 3u) || !txt_ok(v + 1, n - 1u, UB_ZNAME - 1u)) return 0;
        for (uint32_t i = 0; i < UB_ZNAME; i++) b[i] = i < n - 1u ? (char)v[1 + i] : 0;
        ub_zone_name_set(s, v[0], b); return 1; }
    case UB_BS_PNAME: if (n < 1u || n > 7u || !txt_ok(v, n, 7u)) return 0; for (uint32_t i = 0; i < 8u; i++) p->name[i] = i < n ? (char)v[i] : 0; return 1;
    case UB_BS_BATT: if (n != 1u || v[0] > 1u) return 0; s->app_batt = v[0]; return 1;
    case UB_BS_TELCSE: if (n != 1u || v[0] > 1u) return 0; s->tel_cse = v[0]; return 1;
    case UB_BS_TELALT: if (n != 1u || v[0] > 1u) return 0; s->tel_alt = v[0]; return 1;
    case UB_BS_RADIUS: if (n != 1u || v[0] > 5u) return 0; p->radius_i = v[0]; return 1;
    case UB_BS_MINIV: if (n != 1u || v[0] > 1u) return 0; s->min_iv_i = v[0]; return 1;
    case UB_BS_STAND: if (n != 1u || v[0] >= UB_NSTAND) return 0; s->stand_i = v[0]; return 1;
    case UB_BS_CDEG: if (n != 1u || !(v[0] == 0u || v[0] == 20u || v[0] == 30u || v[0] == 45u || v[0] == 60u)) return 0; s->corner_deg = v[0]; return 1;
    case UB_BS_CKMH: if (n != 1u || v[0] < 5u || v[0] > 50u || v[0] % 5u) return 0; s->corner_kmh = v[0]; return 1;
    case UB_BS_CSMA: if (n != 1u || v[0] > 1u) return 0; s->csma = v[0]; return 1;
    case UB_BS_TXD: if (n != 1u || v[0] > 2u) return 0; s->txd_i = v[0]; return 1;
    case UB_BS_COMPASS: if (n != 1u || v[0] > 1u) return 0; s->compass_up = v[0]; return 1;
    case UB_BS_DISP: if (n != 1u || v[0] > 4u) return 0; s->disp_i = v[0]; return 1;
    case UB_BS_BRIGHT: if (n != 1u || v[0] < 10u || v[0] > 100u || v[0] % 10u) return 0; s->bright = v[0]; return 1;
    case UB_BS_TZ: if (n != 1u || (int8_t)v[0] < -24 || (int8_t)v[0] > 28) return 0; s->tz_half = (int8_t)v[0]; return 1;
    case UB_BS_H12: if (n != 1u || v[0] > 1u) return 0; s->h12 = v[0]; return 1;
    case UB_BS_LOWB: if (n != 1u || v[0] < 60u || v[0] > 74u) return 0; s->lowbatt_dv = v[0]; return 1;
    case UB_BS_ECO: if (n != 1u || v[0] > 1u) return 0; s->eco = v[0]; return 1;
    case UB_BS_GPX: if (n != 1u || v[0] > 1u) return 0; s->gpx_on = v[0]; return 1;
    case UB_BS_KEYLOCK: if (n != 1u || v[0] > 1u) return 0; s->keylock = v[0]; return 1;
    default: return 0;
    }
}

/* ================= v0.41: clock + BLE time / position sync ================= */
uint32_t ub_clk_now(const UbClock *c, uint32_t up) { return c->src ? c->base + (up - c->up) : 0u; }
int ub_clk_gps_live(const UbClock *c, uint32_t up) { return c->src == UB_CLK_GPS && up - c->gps_up <= UB_GPS_LIVE_S; }
void ub_clk_gps(UbClock *c, uint32_t utc, uint32_t up, int valid)
{
    if (utc < UB_UNIX_MIN || utc >= UB_UNIX_MAX) return;
    if (valid) { c->base = utc; c->up = up; c->src = UB_CLK_GPS; c->gps_up = up; return; }
    if (c->src == UB_CLK_NONE || c->src == UB_CLK_GPSW) { c->base = utc; c->up = up; c->src = UB_CLK_GPSW; }
}
int ub_clk_ble(UbClock *c, uint32_t utc, uint32_t up)
{
    if (utc < UB_UNIX_MIN || utc >= UB_UNIX_MAX) return -1;
    if (ub_clk_gps_live(c, up)) return 0;          /* never overwrite a live GPS time */
    c->base = utc; c->up = up; c->src = UB_CLK_BLE;
    return 1;
}
int32_t ub_e6_to_u(int32_t e6) { int32_t q = e6 / 5, r = e6 % 5; return 3 * q + (3 * r + (e6 >= 0 ? 2 : -2)) / 5; }   /* v0.46: = (3 e6 +-2) / 5 exactly, without a 64-bit divide */
uint32_t ub_sync_apply(UbClock *c, const uint8_t *v, uint32_t n, uint32_t up, int gps_fix, int32_t *lat, int32_t *lon, uint8_t *pos_set)
{
    uint32_t r = 0, fl;
    if (n != 4u && n != 5u && n != 13u) return UB_SY_BAD;
    fl = n == 4u ? UB_SYNC_TIME : v[4];
    if (!(fl & (UB_SYNC_TIME | UB_SYNC_POS)) || ((fl & UB_SYNC_POS) && n != 13u)) return UB_SY_BAD;
    if (fl & UB_SYNC_POS) {
        int32_t la = (int32_t)rd32(v + 5), lo = (int32_t)rd32(v + 9);
        if (la < -90000000 || la > 90000000 || lo < -180000000 || lo > 180000000) return UB_SY_BAD;
        if (gps_fix) r |= UB_SY_POS_GPS;           /* a live fix is better than the computer's position */
        else { *lat = ub_e6_to_u(la); *lon = ub_e6_to_u(lo); *pos_set = 1; r |= UB_SY_POS_OK; }
    }
    if (fl & UB_SYNC_TIME) {
        int k = ub_clk_ble(c, rd32(v), up);
        if (k < 0) return UB_SY_BAD | r;
        r |= k ? UB_SY_TIME_OK : UB_SY_TIME_GPS;
    }
    return r;
}
const char *ub_wday_de(uint32_t wd) { static const char t[7][3] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" }; return t[wd % 7u]; }
uint32_t ub_hm_fmt(uint32_t m, int h12, char *o)
{
    uint32_t a = 0, h, hh;
    if (m > 1439u) { o[0] = '-'; o[1] = '-'; o[2] = ':'; o[3] = '-'; o[4] = '-'; o[5] = 0; return 5; }
    h = m / 60u; hh = h12 ? (h % 12u ? h % 12u : 12u) : h;
    a = ub_utoa(hh, o, 2); o[a++] = ':'; a += ub_utoa(m % 60u, o + a, 2);
    if (h12) { o[a++] = h < 12u ? 'a' : 'p'; o[a++] = 'm'; }
    o[a] = 0; return a;
}

/* ================= v0.42 ================= */
int ub_from_grid_n(const char *g, int32_t *lat, int32_t *lon)
{
    char c[10]; uint32_t n = 0;
    while (n < 11u && g[n]) n++;
    if (n != 4u && n != 6u && n != 8u && n != 10u) return 0;
    for (uint32_t i = 0; i < n; i++) { char ch = g[i]; if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32); c[i] = ch; }
    if (c[0] < 'A' || c[0] > 'R' || c[1] < 'A' || c[1] > 'R' || c[2] < '0' || c[2] > '9' || c[3] < '0' || c[3] > '9') return 0;
    if (n >= 6u && (c[4] < 'A' || c[4] > 'X' || c[5] < 'A' || c[5] > 'X')) return 0;
    if (n >= 8u && (c[6] < '0' || c[6] > '9' || c[7] < '0' || c[7] > '9')) return 0;
    if (n >= 10u && (c[8] < 'A' || c[8] > 'X' || c[9] < 'A' || c[9] > 'X')) return 0;
    /* in 1/48 of a unit (1e-4 arcmin): every square size and its centre are whole numbers */
    uint64_t x = (uint64_t)((c[0] - 'A') * 20 + (c[2] - '0') * 2) * UB_U_PER_DEG * 48, y = (uint64_t)((c[1] - 'A') * 10 + (c[3] - '0')) * UB_U_PER_DEG * 48;   /* v0.46: unsigned (all >= 0) */
    uint64_t wx = 2ULL * UB_U_PER_DEG * 48, wy = 1ULL * UB_U_PER_DEG * 48;
    if (n >= 6u) { wx /= 24; wy /= 24; x += (uint32_t)(c[4] - 'A') * wx; y += (uint32_t)(c[5] - 'A') * wy; }
    if (n >= 8u) { wx /= 10; wy /= 10; x += (uint32_t)(c[6] - '0') * wx; y += (uint32_t)(c[7] - '0') * wy; }
    if (n >= 10u) { wx /= 24; wy /= 24; x += (uint32_t)(c[8] - 'A') * wx; y += (uint32_t)(c[9] - 'A') * wy; }
    x += wx / 2; y += wy / 2;
    *lon = (int32_t)((x + 24) / 48) - 180 * UB_U_PER_DEG;
    *lat = (int32_t)((y + 24) / 48) - 90 * UB_U_PER_DEG;
    return (int)n;
}
uint32_t ub_b91(uint32_t v, uint32_t n, uint8_t *o)
{
    for (uint32_t i = n; i-- > 0; ) { o[i] = (uint8_t)(33u + v % 91u); v /= 91u; }
    return n;
}
static uint32_t hund(int32_t u) { uint32_t a = (uint32_t)(u < 0 ? -u : u); return (a + 50u) / 100u; }   /* hundredths of a minute */
uint32_t ub_mice_dest(const UbPos *p, char d[7])
{
    uint32_t hl = hund(p->lat), deg = hl / 6000u, mn = (hl % 6000u) / 100u, hh = hl % 100u, lond = hund(p->lon) / 6000u;
    uint8_t dg[6] = { (uint8_t)(deg / 10u), (uint8_t)(deg % 10u), (uint8_t)(mn / 10u), (uint8_t)(mn % 10u), (uint8_t)(hh / 10u), (uint8_t)(hh % 10u) };
    uint32_t bit[6] = { 1u, 1u, 0u, p->lat >= 0, lond < 10u || lond >= 100u, p->lon < 0 };   /* message A,B,C = 1,1,0 "En Route" */
    for (uint32_t i = 0; i < 6u; i++) d[i] = (char)(bit[i] ? 'P' + dg[i] : '0' + dg[i]);
    d[6] = 0;
    return 6;
}
static uint32_t cmp_spd(uint32_t kn)            /* compressed speed byte value s: 1.08^s - 1 ~ knots */
{
    float v = 1.0f, best = 1e9f; uint32_t bs = 0;
    for (uint32_t s = 0; s < 90u; s++) { float e = v - 1.0f - (float)kn; if (e < 0) e = -e; if (e < best) { best = e; bs = s; } v *= 1.08f; }
    return bs;
}
static uint32_t info_tail(const UbPos *p, uint8_t *o, uint32_t n, int alt)
{
    if (alt && p->has_alt) {
        int32_t a = p->alt_ft;
        o[n++] = '/'; o[n++] = 'A'; o[n++] = '=';
        if (a < 0) { o[n++] = '-'; n += dig(o + n, (uint32_t)(-a > 99999 ? 99999 : -a), 5); }
        else n += dig(o + n, (uint32_t)(a > 999999 ? 999999 : a), 6);
    }
    if (p->comment) for (const char *c = p->comment; *c && n < 80; c++) o[n++] = (uint8_t)*c;
    if (p->batt_dv >= 0) {
        o[n++] = ' ';
        if (p->batt_dv >= 100) o[n++] = (uint8_t)('0' + p->batt_dv / 100);
        o[n++] = (uint8_t)('0' + (p->batt_dv / 10) % 10); o[n++] = '.'; o[n++] = (uint8_t)('0' + p->batt_dv % 10); o[n++] = 'V';
    }
    return n;
}
static uint32_t info_comp(const UbPos *p, uint8_t *o)
{
    uint32_t n = 0;
    /* APRS 1.0.1 ch. 9: y = 380926 (90 - lat), x = 190463 (180 + lon), lat/lon in degrees = units / 600000 */
    uint32_t y = (uint32_t)(((uint64_t)380926u * (uint32_t)(54000000 - p->lat)) / 600000u), x = (uint32_t)(((uint64_t)190463u * (uint32_t)(108000000 + p->lon)) / 600000u);   /* v0.46: both factors >= 0, unsigned 64-bit divide (no signed one linked) */
    o[n++] = '!'; o[n++] = (uint8_t)p->sym_table; n += ub_b91(y, 4, o + n); n += ub_b91(x, 4, o + n); o[n++] = (uint8_t)p->sym_code;
    if (p->has_cse) { uint32_t c = (p->course % 360u + 2u) / 4u % 90u; o[n++] = (uint8_t)(33u + c); o[n++] = (uint8_t)(33u + cmp_spd(p->speed_kn)); }
    else { o[n++] = ' '; o[n++] = 's'; }      /* no course/speed: c = space, s and T ignored by the spec */
    o[n++] = (uint8_t)(33u + 0x3Eu);         /* T: current fix, RMC source, "other tracker" origin */
    return info_tail(p, o, n, 1);
}
static uint32_t info_mice(const UbPos *p, uint8_t *o)
{
    uint32_t n = 0, hn = hund(p->lon), deg = hn / 6000u, mn = (hn % 6000u) / 100u, hh = hn % 100u, kn = p->has_cse ? (p->speed_kn > 799u ? 799u : p->speed_kn) : 0u;
    uint32_t crs = p->has_cse ? (p->course % 360u ? p->course % 360u : 360u) : 0u, d;
    d = deg < 10u ? deg + 90u : deg < 100u ? deg : deg < 110u ? deg - 20u : deg - 100u;
    o[n++] = 0x60u;                           /* grave accent: Mic-E, current GPS data */
    o[n++] = (uint8_t)(d + 28u); o[n++] = (uint8_t)((mn < 10u ? mn + 60u : mn) + 28u); o[n++] = (uint8_t)(hh + 28u);
    { uint32_t sp = kn / 10u + 28u, dc = (kn % 10u) * 10u + crs / 100u + 28u; o[n++] = (uint8_t)(sp < 32u ? sp + 80u : sp); o[n++] = (uint8_t)(dc < 32u ? dc + 4u : dc); }  /* printable: +800 kn / +400 deg, removed by decoders */ o[n++] = (uint8_t)(crs % 100u + 28u);
    o[n++] = (uint8_t)p->sym_code; o[n++] = (uint8_t)p->sym_table;
    if (p->has_alt) { int32_t m = (p->alt_ft * 3048 + (p->alt_ft >= 0 ? 5000 : -5000)) / 10000 + 10000; if (m < 0) m = 0; n += ub_b91((uint32_t)m, 3, o + n); o[n++] = '}'; }
    return info_tail(p, o, n, 0);
}
void ub_ext_defaults(UbExtra *e) { zfill(e, sizeof *e); e->ver = 1; }
int ub_ext_set(UbExtra *e, uint32_t id, const uint8_t *v, uint32_t n)
{
    if (id == UB_BS_PKTF) { if (n != 1u || v[0] >= UB_NFMT) return 0; e->pkt_fmt = v[0]; return 1; }
    if (id == UB_BS_TARGET) {
        char g[11]; int32_t la, lo;
        if (n == 0u) { zfill(e->tgt, sizeof e->tgt); e->tgt_set = 0; return 1; }
        if (n > 10u) return 0;
        for (uint32_t i = 0; i < 11u; i++) { char ch = i < n ? (char)v[i] : 0; if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32); g[i] = ch; }
        if (!ub_from_grid_n(g, &la, &lo)) return 0;
        for (uint32_t i = 0; i < 11u; i++) e->tgt[i] = g[i];
        e->tgt_lat = la; e->tgt_lon = lo; e->tgt_set = 1; return 1;
    }
    return 0;
}
int ub_rt_hdr(const uint8_t h[16], UbRoute *r)
{
    uint32_t n = rd32(h + 8);
    if (h[0] != 'U' || h[1] != 'B' || h[2] != 'R' || h[3] != 'T' || h[4] != 1u || n < 2u || n > UB_RT_MAXPTS) return 0;
    r->n = n; r->crc = (uint16_t)rd16(h + 12); return 1;
}
void ub_rt_mkhdr(uint32_t n, uint16_t crc, uint8_t h[16])
{
    zfill(h, 16); h[0] = 'U'; h[1] = 'B'; h[2] = 'R'; h[3] = 'T'; h[4] = 1;
    h[8] = (uint8_t)n; h[9] = (uint8_t)(n >> 8); h[10] = (uint8_t)(n >> 16); h[11] = (uint8_t)(n >> 24); h[12] = (uint8_t)crc; h[13] = (uint8_t)(crc >> 8);
}
int ub_rt_write_ok(uint32_t off, uint32_t n) { return n >= 1u && n <= 256u && off + n <= UB_RT_SIZE && (off & 0xFFu) + n <= 256u; }
void ub_prof_add(UbProf *p, int32_t a)
{
    if (a > 9000) a = 9000;
    if (a < -500) a = -500;
    p->a[p->head] = (int16_t)a; p->head = (uint8_t)((p->head + 1u) % UB_PROF_N); if (p->n < UB_PROF_N) p->n++;
}
int16_t ub_prof_get(const UbProf *p, uint32_t i) { return p->a[(p->head + UB_PROF_N - p->n + i) % UB_PROF_N]; }
void ub_prof_range(const UbProf *p, int32_t *lo, int32_t *hi)
{
    int32_t a = 32767, b = -32768;
    for (uint32_t i = 0; i < p->n; i++) { int32_t v = ub_prof_get(p, i); if (v < a) a = v; if (v > b) b = v; }
    if (!p->n) { a = 0; b = 0; }
    if (b - a < 20) { int32_t m = (a + b) / 2; a = m - 10; b = m + 10; }
    *lo = a; *hi = b;
}
uint32_t ub_prof_px(int32_t a, int32_t lo, int32_t hi, uint32_t h)
{
    int32_t v; if (hi <= lo) return 1u;
    v = 1 + ((a - lo) * (int32_t)(h - 1u) + (hi - lo) / 2) / (hi - lo);   /* v0.46: 16-bit altitudes x short bar height fit in 32 bits */
    return v < 1 ? 1u : v > (int32_t)h ? h : (uint32_t)v;
}
