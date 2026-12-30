/* UV-Beacon32 main program: screens, menu, beaconing loop. GPL-3.0-or-later. See ub32_a.h for credits.
 * v0.2: 10 px bezel-safe layout on every screen, compass rose + locator home screen, grouped menu with value
 * subpages and two-line help, named privacy zones, trip day-counter reset, About page. */

#include "ub32_a.h"
/* v0.4: map labels without overlap (transparent, compact font at overview, key 5), bolder roads, km/mi scale bar,
 * larger Settings font, BLE link (config, control, GPX, firmware update over Bluetooth as WaveX 9.0 does it). */
static uint32_t ble_on, ble_ok, ble_bi, ble_t, ble_rx_t, ble_n, ble_need, ble_redraw, ble_frames, ble_auth;
static uint32_t ble_ok_ck, ble_ok_s, ble_seen, ble_shown;   /* v0.50.2: last valid BLE frame (ck_t and up_s) */
static uint32_t k_last, k_stable, k_held, k_swallow, k_sos_t0, k_sos_cd;
static uint32_t ble_link(void), ble_active(void);
static void draw_sos_cd(uint32_t secs);
static uint32_t fm_seek_key(uint32_t sk);
static void ble_set(uint32_t on);
/* GPS power and UART (WaveX gps_start / gps_stop without the Bluetooth branches) */
static void gps_start(void)
{
    __asm__ volatile("cpsid i");
    R32(0x4002101Cu) |= 1u << 17;
    R32(GPIOA + 0x20) = (R32(GPIOA + 0x20) & ~0xFF00u) | 0x1100u;
    R32(GPIOA + PUPDR) = (R32(GPIOA + PUPDR) & ~(3u << 6)) | (1u << 6);
    R32(GPIOA + MODER) = (R32(GPIOA + MODER) & ~(0xFu << 4)) | (0xAu << 4);
    U2_CR1 = 0; U2_BRR = cable_brr * 12u; U2_CR1 = 0x0Cu; U2_CR1 |= 0x20u; U2_CR1 |= 1u;
    R32(0x20001000u) = (uint32_t)idle_isr; R32(0x20001004u) = (uint32_t)u1_drain_isr;
    R32(0x20001008u) = (uint32_t)gps_isr; R32(0x2000100Cu) = (uint32_t)idle_isr;
    NVIC_ICER = 0xFFFFFFFFu; NVIC_ICPR = 0xFFFFFFFFu; NVIC_ISER = 1u << 28;
    gq_r = gq_w; gl_n = 0; g_fix = g_sats = g_valid = 0; g_time[0] = g_date[0] = 0;   /* no stale time after a pause */
    R32(GPIOB + BRR) = GPS_PWR; make_output(GPIOB, 0);      /* PB0 low = GPS on */
    gps_on = 1;
    __asm__ volatile("cpsie i");
}
static void gps_stop(void)
{
    __asm__ volatile("cpsid i");
    NVIC_ICER = 0xFFFFFFFFu; U2_CR1 = 0;
    R32(GPIOB + BSRR) = GPS_PWR;                            /* PB0 high = GPS off */
    gps_on = 0; g_fix = 0;
}
static uint32_t moving(void) { return g_valid && g_kn10 >= 15u; }

/* ---------------- small text helpers ---------------- */
static char L[32];
static void lclr(void) { for (uint32_t i = 0; i < 31u; i++) L[i] = ' '; L[31] = 0; }
static uint32_t lput(uint32_t at, const char *s) { while (*s && at < 30u) L[at++] = *s++; return at; }
static uint32_t lnum(uint32_t at, uint32_t v, uint32_t w) { char b[12]; ub_utoa(v, b, w); return lput(at, b); }
static uint32_t lsnum(uint32_t at, int32_t v) { if (v < 0) { L[at++] = '-'; v = -v; } return lnum(at, (uint32_t)v, 1); }
static void rowx(const Font *f, int32_t x, int32_t y, uint32_t maxc, uint32_t fg, uint32_t bg) { if (maxc < 31u) L[maxc] = 0; stxt(f, x, y, L, fg, bg); }
static void row(const Font *f, uint32_t y, uint32_t fg) { rowx(f, SX, (int32_t)y, (uint32_t)SW / f->w, fg, C_BG); }
static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static void degmark(int32_t x, int32_t y, uint32_t c) { rect(x, y, 4, 1, c); rect(x, y + 3, 4, 1, c); rect(x, y, 1, 4, c); rect(x + 3, y, 1, 4, c); }
static uint32_t dist_disp(uint32_t at, uint32_t m)   /* metric: m / km, imperial: ft / yd / mi */
{
    char b[20]; ub_dist_fmt(m, (int)S.imperial, 0, b); return lput(at, b);
}
static uint32_t dist_cmp(uint32_t at, uint32_t m) { char b[20]; ub_dist_fmt(m, (int)S.imperial, 1, b); return lput(at, b); }
static uint32_t alt_disp(uint32_t at, int32_t m) { char b[20]; ub_alt_fmt(m, (int)S.imperial, b); return lput(at, b); }
static uint32_t alt_num(uint32_t at, int32_t m) { return lsnum(at, ub_alt_conv(m, (int)S.imperial)); }
static uint32_t spd_disp(uint32_t kmh10x) { return ub_speed10(kmh10x, (int)S.imperial); }
static uint32_t local_t(void) { uint32_t u = utc_now(); return u ? u + (uint32_t)((int32_t)S.tz_half * 1800) : 0; }
static uint32_t time_disp(uint32_t at, int secs)
{
    uint32_t y, mo, d, h, mi, s, wd, t = local_t();
    if (!t) return lput(at, secs ? "--:--:--" : "--:--");
    ub_civil(t, &y, &mo, &d, &h, &mi, &s, &wd);
    uint32_t hh = S.h12 ? (h % 12u ? h % 12u : 12u) : h;
    at = lnum(at, hh, 2); L[at++] = ':'; at = lnum(at, mi, 2);
    if (secs) { L[at++] = ':'; at = lnum(at, s, 2); }
    if (S.h12) at = lput(at, h < 12u ? "am" : "pm");
    return at;
}
static uint32_t date_short(uint32_t at)                    /* "So 13.12" (German weekday, v0.41) */
{
    uint32_t y, mo, d, h, mi, s, wd, t = local_t();
    if (!t) return lput(at, L_TEXT("no date", "kein Datum"));
    ub_civil(t, &y, &mo, &d, &h, &mi, &s, &wd);
    at = lput(at, ub_wday_de(wd)); L[at++] = ' '; at = lnum(at, d, 2); L[at++] = '.'; return lnum(at, mo, 2);
}
static uint32_t coord_disp(uint32_t at, int32_t u, char pos, char neg)
{
    uint32_t a = (uint32_t)(u < 0 ? -u : u);
    at = lnum(at, a / 600000u, 1); L[at++] = ' '; at = lnum(at, (a % 600000u) / 10000u, 2); L[at++] = '.'; at = lnum(at, (a % 10000u) / 10u, 3);
    L[at++] = ' '; L[at++] = u < 0 ? neg : pos; return at;
}
static int in_quiet(void)
{
    if (!g_fix) return 0;
    { UbZone z[UB_NZONES]; ub_cfg_zones(&S, z); return ub_in_zone_hyst(z, UB_NZONES, g_lati, g_loni, (int)was_in_zone); }
}
static const char *status_str(void)
{
    if (txing) return "TX";
    if (!ub_call_valid(S.call)) return L_TEXT("NO CALLSIGN", "KEIN RUFZ.");
    if (!S.auto_beacon) return L_TEXT("BEACON OFF", "BAKE AUS");
    if (csma_busy) return "CSMA BUSY";
    if (in_quiet()) return L_TEXT("QUIET ZONE", "RUHEZONE");
    if (batt && batt_dv() < S.lowbatt_dv) return L_TEXT("LOW BATT", "AKKU SCHWACH");
    if (!gps_on) return L_TEXT("SLEEP", "SCHL\203FT");
    if (!g_fix) return L_TEXT("GPS SEARCH", "GPS-SUCHE");
    return "TRACKING";
}
static void batt_txt(void) { uint32_t v = batt_dv(), at; lclr(); at = lnum(0, v / 10u, 1); L[at++] = '.'; at = lnum(at, v % 10u, 1); L[at++] = 'V'; L[at] = 0; }
static void top_bar(const char *title)                     /* title bar inside the safe area */
{
    rect(SX, SY, SW, 21, C_TILE);
    lclr(); lput(0, title); rowx(&F_SML, SX + 3, SY + 2, 21, C_TEXT, C_TILE);
    batt_txt(); stxt(&F_SML, SR - 3 - 8 * (int32_t)slen(L), SY + 2, L, C_TEXT, C_TILE);
    rect(SX, SY + 21, SW, 1, C_ACCENT);
}
static void footer(void)
{
    lclr();
    if (msg_t) lput(0, msg); else if (S.keylock) lput(0, L_LOCKED_FTR); else lput(0, scr == SC_FM ? L_TEXT("OK:menu #:view *:presets", "OK:Men\202 #:weiter *:Sender") : L_TEXT("OK:menu #:view *:theme", "OK:Men\202 #:weiter *:Design"));
    row(&F_SML, 293, msg_t ? C_ACCENT : C_DIM);
}
static void dline(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t t, uint32_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        rect(x0 - t / 2, y0 - t / 2, t, t, c);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void arrow(int32_t cx, int32_t cy, uint32_t ang, int32_t len, int32_t tail, uint32_t c)   /* needle with head */
{
    int32_t tx, ty, ax, ay, bx, by, kx, ky;
    ub_polar((int32_t)ang, len, &tx, &ty); ub_polar((int32_t)ang + 180, tail, &kx, &ky);
    ub_polar((int32_t)ang + 155, len / 3 + 4, &ax, &ay); ub_polar((int32_t)ang + 205, len / 3 + 4, &bx, &by);
    if (tail) dline(cx, cy, cx + kx, cy + ky, 3, C_DIM);
    dline(cx, cy, cx + tx, cy + ty, 4, c);
    for (int32_t k = 0; k <= 8; k++) {                      /* filled head: fan of lines from the tip */
        int32_t px = tx + ax + ((bx - ax) * k) / 8, py = ty + ay + ((by - ay) * k) / 8;
        dline(cx + tx, cy + ty, cx + px, cy + py, 2, c);
    }
}
static uint32_t moving(void);
static uint32_t cur_pos(int32_t *la, int32_t *lo)   /* 2 = live GPS fix, 1 = last known / BLE-synced position, 0 = none */
{
    if (g_fix) { *la = g_lati; *lo = g_loni; return 2u; }
    if (ST.last_set) { *la = ST.last_lat; *lo = ST.last_lon; return 1u; }
    return 0u;
}
static uint32_t heading_ok(void) { return (uint32_t)ub_heading_valid((int)g_fix, (int)g_valid, kmh10); }

/* ---------------- compass rose (GPS course over ground) ---------------- */
static uint32_t rose_key;               /* set to ~0 in main_c (no .data) */
static void lubber(int32_t cx, int32_t cy, int32_t r)     /* fixed blue triangle at 12 o'clock = direction of travel */
{
    int32_t v[6]; ub_lubber(cx, cy, r, v);
    for (int32_t y = v[3]; y <= v[1]; y++) { int32_t hw = (v[4] - v[0]) * (v[1] - y) / (v[1] - v[3]); rect(v[0] - hw, y, 2 * hw + 1, 1, C_BLUE); }
}
static void draw_rose(int32_t cx, int32_t cy, int32_t r, int full)
{
    uint32_t ok = heading_ok(), hd = ok ? g_course % 360u : 0u, up = S.compass_up && ok;
    uint32_t key = (ok << 16) | (up << 15) | (hd & ~1u);   /* redraw only when the 2-degree step changes */
    if (!full && key == rose_key) return;
    rose_key = key;
    rect(cx - r - 2, cy - r - 9, 2 * r + 5, 2 * r + 12, C_BG);
    for (uint32_t a = 0; a < 360u; a += ok ? 6u : 12u) {    /* ring: solid with a heading, dashed without */
        int32_t dx, dy; ub_polar((int32_t)a, r, &dx, &dy); rect(cx + dx - 1, cy + dy - 1, 3, 3, C_DIM);
    }
    for (uint32_t m = 0; m < 360u; m += 30u) {               /* ticks, major at the cardinals */
        uint32_t a = ub_rose_angle(m, hd, (int)up); int32_t x0, y0, x1, y1;
        ub_polar((int32_t)a, r - (m % 90u ? 6 : 11), &x0, &y0); ub_polar((int32_t)a, r - 1, &x1, &y1);
        dline(cx + x0, cy + y0, cx + x1, cy + y1, m % 90u ? 1 : 2, m == 0u ? C_RED : C_TEXT);
    }
    { static const char cn[4][2] = { "N", "E", "S", "W" };
      for (uint32_t k = 0; k < 4u; k++) { int32_t dx, dy; ub_polar((int32_t)ub_rose_angle(k * 90u, hd, (int)up), r - 20, &dx, &dy);
          stxt(&F_SML, cx + dx - 4, cy + dy - 8, cn[k], k ? C_TEXT : C_RED, C_BG); } }
    if (ok) arrow(cx, cy, ub_rose_angle(hd, hd, (int)up), r - 30, 12, C_ACCENT);
    rect(cx - 3, cy - 3, 7, 7, ok ? C_ACCENT : C_DIM);
    lubber(cx, cy, r);
}
static void mini_compass_bg(int32_t cx, int32_t cy, uint32_t bg)   /* 13 px dial + needle */
{
    rect(cx - 6, cy - 6, 13, 13, bg);
    for (uint32_t a = 0; a < 360u; a += 45u) { int32_t dx, dy; ub_polar((int32_t)a, 6, &dx, &dy); rect(cx + dx, cy + dy, 1, 1, a ? C_DIM : C_RED); }
    if (heading_ok()) { int32_t dx, dy; ub_polar((int32_t)(g_course % 360u), 5, &dx, &dy); dline(cx, cy, cx + dx, cy + dy, 2, C_RED); }
    rect(cx - 1, cy - 1, 2, 2, C_TEXT);
}
/* ---------------- Avionics / Instrument drawing primitives (v0.50) ---------------- */
static void brackets(int32_t x, int32_t y, int32_t w, int32_t h, int32_t len, uint32_t c)
{
    rect(x, y, len, 1, c); rect(x, y, 1, len, c);
    rect(x + w - len, y, len, 1, c); rect(x + w - 1, y, 1, len, c);
    rect(x, y + h - 1, len, 1, c); rect(x, y + h - len, 1, len, c);
    rect(x + w - len, y + h - 1, len, 1, c); rect(x + w - 1, y + h - len, 1, len, c);
}
static uint32_t gps_qual_col(void)
{
    if (!gps_on) return C_DIM;
    if (!g_fix) return C_RED;
    return (g_hdop10 && g_hdop10 > 25u) ? C_ORNG : C_GREEN;
}
static int geoid_active(void) { return S.geoid_mode == 0u || (S.geoid_mode == 1u && S.geoid_off != 0); }
static const char *alt_tag(void) { return geoid_active() ? L_TEXT("ALT GEO", "H\204HE GEO") : L_TEXT("ALT", "H\204HE"); }
static const char *const act_nm[6] = { L_ACT0, L_ACT1, L_ACT2, L_ACT3, L_ACT4, L_ACT5 };
static void draw_arc(int32_t cx, int32_t cy, int32_t r, int32_t a0, int32_t a1, int32_t thick, uint32_t c)
{
    for (int32_t a = a0; a <= a1; a += 3) {
        int32_t deg = a < 0 ? a + 360 : a % 360, dx, dy;
        for (int32_t dr = 0; dr < thick; dr++) {
            ub_polar(deg, r - dr, &dx, &dy);
            rect(cx + dx - 1, cy + dy - 1, 2, 2, c);
        }
    }
}
static void draw_keybar(const char *def)
{
    rect(SX, SB - 20, SW, 1, C_SEG);
    rect(SX, SB - 19, SW, 19, C_BG);
    lclr(); lput(0, msg_t ? msg : def);
    rowx(&F_SML, SX + 2, SB - 18, 27, msg_t ? C_ACCENT : C_DIM, C_BG);
}
/* The one top bar of Home, Speedo and Map (SY..SY+21, 22 px, accent line at SY+21): label | BT | GPS sats | heading | battery.
 * label = NULL: callsign-SSID (Home, Speedo); else a short text (Map: map name). Everything else is identical on all three. */
static void status_bar(const char *label)
{
    uint32_t a, fixc = gps_qual_col(), lc = C_TEXT, lowb = batt && batt_dv() < S.lowbatt_dv;
    rect(SX, SY, SW, 21, C_TILE);
    lclr();
    if (label) lput(0, label);
    else if (ub_call_valid(S.call)) { a = lput(0, S.call); L[a++] = '-'; a = lnum(a, P.ssid, 1); }
    else { lput(0, L_NO_CALL); lc = C_ORNG; }
    rowx(&F_SML, SX + 2, SY + 2, 9, lc, C_TILE);
    /* SAT count colored by HDOP quality: Green good 3D, Amber weak HDOP, Red no fix */
    draw_bits(78, SY + 4, ic_gps, 13, 12, 1, fixc, C_TILE);
    lclr(); ub_fmt_sats((int)gps_on, g_sats, L); rowx(&F_SML, 92, SY + 2, 2, fixc, C_TILE);
    draw_bits(112, SY + 4, ic_bt, 13, 7, 1, ble_active() ? C_BLUE : ble_on ? C_ACCENT : C_DIM, C_TILE);
    /* TX Power or FM badge */
    lclr(); lput(0, fm_run ? "FM" : pow_nm[P.power % 5u]);
    rowx(&F_S8, 123, SY + 2, 4, fm_run ? C_GREEN : C_DIM, C_TILE);
    /* Battery Voltage (V) + low-voltage warning */
    batt_txt();
    stxt(&F_SML, SR - 2 - 8 * (int32_t)slen(L), SY + 2, L, lowb ? C_RED : C_TEXT, C_TILE);
    rect(SX, SY + 21, SW, 1, C_ACCENT);
}

/* Static avionics compass ring + fast, flicker-free moving needle */
static uint32_t av_rose_key;
static int32_t av_old_dx, av_old_dy;
static void draw_av_compass(int32_t cx, int32_t cy, int32_t r, int full)
{
    uint32_t ok = heading_ok(), crs = g_course % 360u, key = (ok << 16) | (ok ? (crs / 3u) : 0u);
    if (full) {
        rect(cx - r - 6, cy - r - 6, 2 * r + 13, 2 * r + 13, C_BG);
        for (uint32_t a = 0; a < 360u; a += 15u) {
            int32_t dx, dy, tl = (a % 90u == 0u) ? 5 : (a % 45u == 0u) ? 3 : 1;
            ub_polar((int32_t)a, r, &dx, &dy);
            rect(cx + dx, cy + dy, 1, 1, a == 0u ? C_RED : C_DIM);
            if (tl > 1) {
                int32_t ix, iy; ub_polar((int32_t)a, r - tl, &ix, &iy);
                dline(cx + ix, cy + iy, cx + dx, cy + dy, 1, a == 0u ? C_RED : C_DIM);
            }
        }
        stxt(&F_S8, cx - 4, cy - r - 1, "N", C_RED, C_BG);
        av_rose_key = 0xFFFFFFFFu; av_old_dx = av_old_dy = 0;
    }
    if (key == av_rose_key) return;
    if (av_old_dx || av_old_dy) {
        dline(cx, cy, cx + av_old_dx, cy + av_old_dy, 3, C_BG);
        dline(cx, cy, cx - av_old_dx / 3, cy - av_old_dy / 3, 2, C_BG);
    }
    if (ok) {
        int32_t dx, dy; ub_polar((int32_t)crs, r - 9, &dx, &dy);
        dline(cx, cy, cx - dx / 3, cy - dy / 3, 2, C_DIM);
        dline(cx, cy, cx + dx, cy + dy, 3, C_ACCENT);
        av_old_dx = dx; av_old_dy = dy;
    } else { av_old_dx = av_old_dy = 0; }
    rect(cx - 2, cy - 2, 5, 5, ok ? C_TEXT : C_DIM);
    av_rose_key = key;
}

#define P_MINIV (S.p_min_iv_i[S.prof & 3u] % UB_NMINIV)
#define P_STAND (S.p_stand_i[S.prof & 3u] % UB_NSTAND)
#define P_CDEG  (S.p_cdeg[S.prof & 3u])
#define P_CKMH  (S.p_ckmh[S.prof & 3u])
#define P_CMINS (S.p_cmin_s[S.prof & 3u])
#define P_AMBIG (S.p_ambig[S.prof & 3u])

static uint32_t next_bcn_s(void)
{
    uint32_t iv = S.bcn_mode ? (uint32_t)ub_fixed_s[S.fixed_iv_i % UB_NFIXED] : (moving() ? (uint32_t)ub_min_iv_s[P_MINIV] : UB_STAND_S(P_STAND));
    if (!iv || !BS.have) return 0u;
    uint32_t el = up_s - BS.last_t;
    return el >= iv ? 0u : iv - el;
}

/* ---------------- Avionics Cockpit Main Screen (SC_TRACK) ---------------- */
static void draw_track(int full)
{
    char g8[9], d[4]; uint32_t a, ok = heading_ok(), fr = cur_freq(), quiet = (uint32_t)in_quiet();
    if (full) { lcd_clear(); av_rose_key = 0xFFFFFFFFu; }
    status_bar(0);
    /* Upper instrument block (y=34..128): static compass ring left, heading + profile + mode + symbol right */
    draw_av_compass(SX + 45, 81, 39, full);
    rect(SX + 95, 35, 1, 92, C_SEG);
    ub_fmt_deg3((int)ok, g_course, d);
    lclr(); a = lput(0, d); if (ok) { a++; lput(a, ub_card16(g_course)); }
    rowx(&F_MED, SX + 101, 36, 9, ok ? C_TEXT : C_DIM, C_BG);
    degmark(SX + 101 + 33, 38, ok ? C_TEXT : C_DIM);
    /* Profile badge + APRS symbol + mode */
    lclr(); lput(0, P.name); rowx(&F_SML, SX + 101, 63, 9, C_ACCENT, C_BG);
    draw_sym(SR - 20, 61, sym_index(P.st, P.sc), 1, C_BG);
    { const char *md = !S.auto_beacon ? "MAN" : quiet ? "PRIV" : S.eco && still_s > 300u ? "ECO" : S.bcn_mode ? "FIX" : "TRK";
      uint32_t mc = !S.auto_beacon ? C_ORNG : quiet ? C_YEL : g_fix ? C_GREEN : C_RED;
      rect(SX + 101, 84, 46, 17, C_TILE);
      lclr(); lput(0, md); rowx(&F_S8, SX + 105, 84, 5, mc, C_TILE); }
    { uint32_t pct = batt_pct(); lclr(); a = lnum(0, pct, 1); lput(a, "%");
      rowx(&F_S8, SR - 36, 84, 4, batt && batt_dv() < S.lowbatt_dv ? C_RED : C_DIM, C_BG); }
    lclr(); time_disp(0, 1); rowx(&F_SML, SX + 101, 106, 10, C_TEXT, C_BG);

    /* Center 8-char Maidenhead Locator in sharp corner-bracket frame (y=132..172) */
    { int32_t pla, plo; uint32_t pk = cur_pos(&pla, &plo);
      brackets(SX, 132, SW, 40, 8, pk == 2u ? C_ACCENT : C_SEG);
      lclr(); lput(0, pk == 1u ? (pos_ble ? "LOC BT" : "LAST") : "LOC");
      rowx(&F_S8, SX + 6, 143, 6, C_DIM, C_BG);
      lclr(); if (pk) { ub_to_grid8(pla, plo, g8); lput(0, g8); } else lput(0, "--------");
      rowx(&F_MED, SX + 58, 140, 8, pk == 2u ? C_ACCENT : pk ? C_CYAN : C_DIM, C_BG);
      if (P_AMBIG) {
          static const char *const atag[5] = { "", "200m", "2km", "19km", "111km" };
          lclr(); lput(0, atag[P_AMBIG <= 4u ? P_AMBIG : 4u]);
          rowx(&F_S8, SR - 46, 143, 5, C_ORNG, C_BG);
      } else { rect(SR - 46, 143, 42, 16, C_BG); } }

    /* Telemetry row: ALT GEO + SPD (y=177..224) */
    rect(SX, 176, SW, 1, C_SEG);
    lclr(); lput(0, alt_tag()); rowx(&F_S8, SX + 2, 180, 8, C_DIM, C_BG);
    lclr(); if (alt_ok) alt_disp(0, alt_m); else lput(0, "---"); rowx(&F_MED, SX + 2, 197, 9, C_TEXT, C_BG);
    rect(SX + 112, 178, 1, 44, C_SEG);
    lclr(); lput(0, L_TEXT("SPD", "TEMPO")); rowx(&F_S8, SX + 118, 180, 6, C_DIM, C_BG);
    lclr(); if (g_fix && g_valid) { a = lnum(0, spd_disp(kmh10) / 10u, 1); lput(a, S.imperial ? " mph" : " km/h"); } else lput(0, "---");
    rowx(&F_MED, SX + 118, 197, 9, g_fix && g_valid ? C_CYAN : C_DIM, C_BG);

    /* Coordinates line (y=224..240) */
    rect(SX, 223, SW, 1, C_SEG);
    lclr(); if (g_fix) { a = coord_disp(0, g_lati, 'N', 'S'); a = lput(a, " "); coord_disp(a, g_loni, 'E', 'W'); }
    else lput(0, L_WAIT_FIX);
    rowx(&F_S8, SX + 2, 226, 27, g_fix ? C_DIM : C_ORNG, C_BG);

    /* Segmented SmartBeacon Countdown Bar (y=245..278) */
    rect(SX, 245, SW, 1, C_SEG);
    { uint32_t mhz = fr / 100000u, khz = (fr % 100000u) / 100u, rem = next_bcn_s();
      uint32_t iv = S.bcn_mode ? (uint32_t)ub_fixed_s[S.fixed_iv_i % UB_NFIXED] : (moving() ? (uint32_t)ub_min_iv_s[P_MINIV] : UB_STAND_S(P_STAND));
      uint32_t active = S.auto_beacon && !quiet && iv && BS.have;
      uint32_t segs = 22u, filled = !active ? 0u : (rem >= iv ? 0u : ((iv - rem) * segs) / iv);
      lclr(); a = lnum(0, mhz, 3); L[a++] = '.'; a = lnum(a, khz, 3);
      a = lput(a, " "); a = lput(a, L_NEXT); L[a++] = ' ';
      if (active) { a = lnum(a, rem, 1); L[a++] = 's'; } else lput(a, "--");
      rowx(&F_S8, SX + 2, 248, 19, C_TEXT, C_BG);
      lclr(); a = lput(0, "TX:"); lnum(a, ST.T.trip.beacons, 1);
      rowx(&F_S8, SR - 62, 248, 7, C_DIM, C_BG);
      for (uint32_t i = 0; i < segs; i++) {
          rect(SX + 2 + (int32_t)(i * 10u), 267, 8, 9, i < filled ? C_ACCENT : C_TILE);
      } }
    { char kb[28]; uint32_t n = 0;
      static const char *const ktag[6] = { "STAT", "OBJ", "PROF", "BCN", "THM", "OFF" };
      const char *s1 = ktag[S.side1_act % 6u], *s2 = ktag[S.side2_act % 6u];
      kb[n++] = 'S'; kb[n++] = '1'; kb[n++] = ':'; for (uint32_t k = 0; s1[k]; k++) kb[n++] = s1[k];
      kb[n++] = ' '; kb[n++] = 'S'; kb[n++] = '2'; kb[n++] = ':'; for (uint32_t k = 0; s2[k]; k++) kb[n++] = s2[k];
      const char *tail = " OK:MN #:SC"; for (uint32_t k = 0; tail[k] && n < 27u; k++) kb[n++] = tail[k];
      kb[n] = 0;
      draw_keybar(kb); }
}

static uint32_t sun_key_day, sun_key_ok;
static int32_t sun_key_lat, sun_key_lon, sun_key_tz;
static uint16_t sun_rise_min, sun_set_min;
static void sun_times_cached(void)
{
    uint32_t u = utc_now(), lt = local_t();
    int32_t tz = (int32_t)S.tz_half * 1800, rl = ST.last_lat / 60000, rn = ST.last_lon / 60000;
    if (!u || !lt || !ST.last_set) { sun_key_ok = 0; sun_rise_min = sun_set_min = UB_SUN_NONE; return; }
    if (sun_key_ok && sun_key_day == lt / 86400u && sun_key_lat == rl && sun_key_lon == rn && sun_key_tz == tz) return;
    ub_sun_times(u, tz, ST.last_lat, ST.last_lon, &sun_rise_min, &sun_set_min);
    sun_key_day = lt / 86400u; sun_key_lat = rl; sun_key_lon = rn; sun_key_tz = tz; sun_key_ok = 1;
}
static void sun_time_txt(uint16_t m) { lclr(); ub_hm_fmt(m == UB_SUN_NONE ? 9999u : m, (int)S.h12, L); }

/* ---------------- Avionics Semicircular Speedometer (SC_SPEEDO) — NO red zone, 0-60/140/260 auto-scale ---------------- */
static uint32_t spd_last_rng;
static void draw_speedo(int full)
{
    char b[8]; uint32_t v = spd_disp(kmh10) / 10u, sv = SPD.smooth10 ? SPD.smooth10 / 10u : v, smax = ub_speedo_max(SPD.range, (int)S.imperial), a;
    int32_t cx = SX + SW / 2, cy = 118, r = 62;
    if (full || spd_last_rng != SPD.range) {
        if (full) lcd_clear();
        else rect(SX, 34, SW, 128, C_BG);
        draw_arc(cx, cy, r, -120, 120, 6, C_TILE);
        /* Crisp scale ticks + 0 / mid / max labels (NO red zone) */
        for (int32_t t = -120; t <= 120; t += 30) {
            int32_t deg = t < 0 ? t + 360 : t, x0, y0, x1, y1;
            ub_polar(deg, r - 9, &x0, &y0); ub_polar(deg, r + 1, &x1, &y1);
            dline(cx + x0, cy + y0, cx + x1, cy + y1, 1, C_DIM);
        }
        lclr(); lput(0, "0"); rowx(&F_S8, SX + 18, 138, 2, C_DIM, C_BG);
        lclr(); lnum(0, smax / 2u, 1); rowx(&F_S8, cx - 12, 35, 4, C_DIM, C_BG);
        lclr(); lnum(0, smax, 1); rowx(&F_S8, SR - 36, 138, 4, C_DIM, C_BG);
        spd_last_rng = SPD.range;
    }
    status_bar(0);
    /* Active speed arc (smooth pointer, no red zone) */
    { int32_t fill_a = smax ? -120 + (int32_t)((sv > smax ? smax : sv) * 240u / smax) : -120;
      draw_arc(cx, cy, r, -120, fill_a, 6, C_ACCENT);
      if (fill_a < 120) draw_arc(cx, cy, r, fill_a + 3, 120, 6, C_TILE); }
    /* Large centered digital speed (unlimited) */
    ub_utoa(v > 999u ? 999u : v, b, 1);
    { uint32_t n = slen(b), w = n * 28u;
      rect(cx - 44, 82, 88, 54, C_BG);
      stxt(&F_BIG, cx - (int32_t)(w / 2u), 82, b, C_TEXT, C_BG); }
    { const char *u = S.imperial ? "mph" : "km/h";
      stxt(&F_SML, cx - (int32_t)(slen(u) * 4u), 139, u, C_CYAN, C_BG); }
    rect(SX, 162, SW, 1, C_SEG);
    lclr(); a = lput(0, "TRIP "); dist_disp(a, ST.T.trip.dist_m); rowx(&F_MED, SX + 2, 167, 19, C_CYAN, C_BG);
    lclr(); a = lput(0, alt_tag()); L[a++] = ' '; if (alt_ok) alt_disp(a, alt_m); else lput(a, "--");
    rowx(&F_SML, SX + 2, 196, 15, C_TEXT, C_BG);
    { int32_t lo, hi; uint32_t gx = 138, gy = 194, gh = 22;
      rect((int32_t)gx, (int32_t)gy, 90, (int32_t)gh + 2, C_TILE);
      ub_prof_range(&PR, &lo, &hi);
      for (uint32_t i = 0; i < PR.n; i++) { uint32_t hpx = ub_prof_px(ub_prof_get(&PR, i), lo, hi, gh);
          rect((int32_t)(gx + 1u + (UB_PROF_N - PR.n) + i), (int32_t)(gy + 1u + gh - hpx), 1, (int32_t)hpx, C_CYAN); } }
    lclr(); a = lput(0, "TIME "); time_disp(a, 0); rowx(&F_MED, SX + 2, 222, 14, C_TEXT, C_BG);
    { int32_t ws;
      sun_times_cached();
      rect(SX, 250, SW, 18, C_BG);
      sun_time_txt(sun_rise_min);
      draw_bits(SX + 2, 253, ic_sunrise, 10, 14, 1, sun_rise_min == UB_SUN_NONE ? C_DIM : C_YEL, C_BG);
      stxt(&F0_SML, SX + 20, 250, L, sun_rise_min == UB_SUN_NONE ? C_DIM : C_TEXT, C_BG);
      sun_time_txt(sun_set_min); ws = 8 * (int32_t)slen(L);
      stxt(&F0_SML, SR - 2 - ws, 250, L, sun_set_min == UB_SUN_NONE ? C_DIM : C_TEXT, C_BG);
      draw_bits(SR - 2 - ws - 4 - 14, 253, ic_sunset, 10, 14, 1, sun_set_min == UB_SUN_NONE ? C_DIM : C_ORNG, C_BG); }
    draw_keybar(L_TEXT("#:SCR  *:THEME  OK:MENU", "#:WEITER *:DESIGN OK:MEN\205"));
}

/* ---------------- Avionics Back-to-Car / Target Bearing Dial (SC_PARK) ---------------- */
static void draw_park(int full)
{
    int32_t tl, tn; uint32_t have, a;
    if (full) lcd_clear();
    status_bar(park_home == 2u ? L_TO_TARGET : park_home ? L_TO_HOME : L_TO_CAR);
    if (park_home == 2u) { tl = E.tgt_lat; tn = E.tgt_lon; have = E.tgt_set; }
    else if (park_home) { tl = S.z[0].lat; tn = S.z[0].lon; have = S.z[0].set; }
    else { tl = ST.park_lat; tn = ST.park_lon; have = ST.park_set; }
    rect(SX, 34, SW, 246, C_BG);
    if (!have) {
        brackets(SX + 8, 86, SW - 16, 90, 10, C_SEG);
        lclr(); lput(0, park_home == 2u ? L_TEXT("No target locator", "Kein Ziel gesetzt") : park_home ? L_TEXT("Home zone not set", "Zone 1 nicht gesetzt") : L_TEXT("No car spot saved", "Kein Parkplatz"));
        rowx(&F_SML, SX + 20, 108, 22, C_ORNG, C_BG);
        lclr(); lput(0, park_home == 2u ? L_TEXT("Menu -> Target", "Men\202: Ziel") : park_home ? L_TEXT("Menu -> Privacy Zones", "Men\202: Privatzonen") : L_TEXT("Press P2 to save car", "P2 speichert Parkplatz"));
        rowx(&F_SML, SX + 20, 136, 22, C_DIM, C_BG);
    } else if (!g_fix) {
        brackets(SX + 8, 86, SW - 16, 90, 10, C_SEG);
        lclr(); lput(0, L_WAIT_FIX); rowx(&F_SML, SX + 24, 122, 22, C_ORNG, C_BG);
    } else {
        uint32_t dm = ub_dist_m(g_lati, g_loni, tl, tn), brg = ub_bearing(g_lati, g_loni, tl, tn);
        uint32_t ang = heading_ok() ? (brg + 360u - g_course % 360u) % 360u : brg;
        int32_t cx = SX + SW / 2, cy = 100, r = 52;
        for (uint32_t d = 0; d < 360u; d += 15u) {
            int32_t dx, dy; ub_polar((int32_t)d, r, &dx, &dy);
            rect(cx + dx, cy + dy, (d % 90u == 0u) ? 2 : 1, (d % 90u == 0u) ? 2 : 1, d == 0u ? C_RED : C_DIM);
        }
        arrow(cx, cy, ang, r - 12, 14, C_ACCENT);
        brackets(SX, 166, SW, 108, 8, C_ACCENT);
        lclr(); a = lput(0, "DIST "); dist_disp(a, dm); rowx(&F_MED, SX + 8, 174, 18, C_TEXT, C_BG);
        lclr(); a = lput(0, "BRG  "); a = lnum(a, brg, 3); a = lput(a, " "); lput(a, ub_card16(brg));
        rowx(&F_MED, SX + 8, 200, 18, C_CYAN, C_BG);
        lclr(); a = lput(0, alt_tag()); L[a++] = ' '; if (alt_ok) alt_disp(a, alt_m); else lput(a, "--");
        rowx(&F_SML, SX + 8, 228, 14, C_DIM, C_BG);
        lclr(); a = lput(0, "TRIP "); dist_cmp(a, ST.T.trip.dist_m);
        rowx(&F_SML, SX + 8, 248, 18, C_DIM, C_BG);
    }
    draw_keybar(!park_home && ST.park_set ? L_TEXT("P2:SAVE DNx2:CLR 0:GOAL", "P2:SPEICH. ABx2:L\204S. 0:ZIEL") : L_TEXT("P2:SAVE  0:GOAL  OK:MENU", "P2:SPEICH. 0:ZIEL OK:MEN\205"));
}

static char ed[40]; static uint32_t ed_n, ed_max, ed_item, ed_mode, ed_lastk, ed_tap_t;   /* mode 0 text, 1 coords/numbers */
static void draw_edit(void);
static uint32_t edit_is_grid(uint32_t i);   /* Maidenhead locator fields: target + zone grids */
static void edit_open(uint32_t item, const char *init, uint32_t max, uint32_t mode)
{
    ed_n = 0; ed_max = max; ed_item = item; ed_mode = mode; ed_lastk = 99;
    while (init[ed_n] && ed_n < max) { ed[ed_n] = init[ed_n]; ed_n++; }
    ed[ed_n] = 0; scr = SC_EDIT;
    draw_edit();                                  /* v0.43: show the editor at once (was drawn only on the next key) */
}
#define MI_CFREQ_ED 0xFDu
static uint8_t ed_ret_sub;
static int edit_allow_space(uint32_t i);
static void edit_info(uint32_t i, const char **ti, const char **l1, const char **l2, const char **ex);
static void draw_edit(void)
{
    const char *ti = L_TEXT("EDIT", "EINGABE"), *l1 = "", *l2 = "", *ex = "";
    edit_info(ed_item, &ti, &l1, &l2, &ex);
    lcd_clear(); top_bar(ti);
    lclr(); { uint32_t a = lput(0, ed_n > 18u ? ed + ed_n - 18u : ed); L[a] = '_'; } row(&F_MED, 44, C_ACCENT);
    { uint32_t col = C_DIM, tmax = 0, is_cm = (ed_item == 5u || ed_item == 10u || ed_item == 11u);
      lclr();
      uint32_t a = lnum(0, ed_n, 1); L[a++] = '/'; a = lnum(a, ed_max, 1);
      if (is_cm) {
          char qb[28]; uint32_t ql = S.qsy_on ? ub_qsy_fmt(S.qsy_freq, S.qsy_tone_i, S.qsy_off_i, qb) + 1u : 0u;
          tmax = ub_comment_max(E.pkt_fmt < UB_NFMT ? E.pkt_fmt : 0u, (int)S.tel_cse, (int)S.tel_alt, ql);
          a = lput(a, "  TX:"); a = lnum(a, tmax, 1);
          if (ed_n > tmax) { a = lput(a, " (-"); a = lnum(a, ed_n - tmax, 1); L[a++] = ')'; col = C_ORNG; }
      }
      row(&F_SML, 72, col); }
    rect(SX, 94, SW, 1, C_SEG);
    lclr(); lput(0, l1); row(&F_SML, 100, C_TEXT);
    lclr(); lput(0, l2); row(&F_SML, 119, C_TEXT);
    lclr(); lput(0, ex); row(&F_SML, 140, C_CYAN);
    rect(SX, 164, SW, 1, C_SEG);
    lclr(); lput(0, ed_mode ? L_TEXT("digits; *=.  P1=-  P2=,", "Ziffern  *=.  P1=-  P2=,") : L_TEXT("keys type (tap again)", "Taste mehrfach dr\202cken")); row(&F_SML, 172, C_DIM);
    if (!ed_mode && edit_allow_space(ed_item)) { lclr(); lput(0, L_SPACE_HINT); row(&F_SML, 192, C_DIM); }
    lclr(); lput(0, L_TEXT("UP/DOWN: delete  OK: save", "AUF/AB: l\201schen OK:sichern")); row(&F_SML, 212, C_DIM);
    lclr(); lput(0, L_TEXT("BACK: cancel", "BACK: abbrechen")); row(&F_SML, 232, C_DIM);
}
static void edit_key(uint32_t k);


/* ---------------- offline map (UBM3 packs spliced after the firmware by the web flasher) ---------------- */
extern const uint8_t __map_start[];
#define MAP_Y0 34
#define MAP_Y1 290
#define MAP_CX (SX + SW / 2)
#define MAP_CY ((MAP_Y0 + MAP_Y1) / 2)
static UbMap maps[4];
static uint32_t map_n, map_i, map_z, map_follow, map_scanned, mk_have;
static int32_t map_vx, map_vy, mk_x, mk_y;
typedef struct { uint32_t c, thick; int32_t px, py, fx, fy; } MapPen;
static int32_t map_zm(void)
{
    const UbMap *m = &maps[map_i]; int32_t a = (int32_t)(SW * 256u) / (m->w ? m->w : 1), b = (int32_t)((MAP_Y1 - MAP_Y0) * 256u) / (m->h ? m->h : 1);
    a = a < b ? a : b; if (a < 1) a = 1;
    return a << map_z;
}
static int32_t map_sx(int32_t qx, int32_t zm) { return MAP_CX + (int32_t)(((int64_t)(qx - map_vx) * zm) >> 8); }
static int32_t map_sy(int32_t qy, int32_t zm) { return MAP_CY - (int32_t)(((int64_t)(qy - map_vy) * zm) >> 8); }
static void mpix(int32_t x, int32_t y, uint32_t c) { if (x >= SX && x < SR && y >= MAP_Y0 && y < MAP_Y1) rect(x, y, 1, 1, c); }
static void mline(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c)   /* clipped to the map window */
{
    int32_t dx, dy, sx, sy, e, n;
    if ((x0 < SX && x1 < SX) || (x0 >= SR && x1 >= SR) || (y0 < MAP_Y0 && y1 < MAP_Y0) || (y0 >= MAP_Y1 && y1 >= MAP_Y1)) return;
    dx = x1 > x0 ? x1 - x0 : x0 - x1; dy = y1 > y0 ? y0 - y1 : y1 - y0; sx = x0 < x1 ? 1 : -1; sy = y0 < y1 ? 1 : -1; e = dx + dy;
    if (dx > 4000 || -dy > 4000) return;
    for (n = 0; n < 4000; n++) {
        int32_t e2;
        mpix(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static int32_t g_zm;
static uint32_t map_nolbl;                         /* key 5: town labels hidden */
static const uint8_t f57[59][7] = {{0,0,0,0,0,0,0},{4,4,4,4,4,0,4},{0,0,0,0,0,0,0},{10,10,31,10,31,10,10},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,21,14,31,14,21,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,31,0,0,0},{0,0,0,0,0,12,12},{1,1,2,4,8,16,16},{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{14,17,1,6,1,17,14},{2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12},{0,4,4,0,4,4,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,31,0,31,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{0,0,0,0,0,0,0},{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,14},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31}};   /* ASCII 32..90, 5x7, from the DC7LR games font; a-z drawn as A-Z */
static void tiny_trans(int32_t x, int32_t y, const char *s, uint32_t fg)   /* 5x7 glyphs, 6 px pitch, only the ink is drawn */
{
    for (; *s; s++, x += 6) {
        uint32_t ch = (uint8_t)*s; if (ch >= 'a' && ch <= 'z') ch -= 32u;
        if (ch < 32u || ch > 90u) continue;
        for (uint32_t r = 0; r < 7u; r++) { uint32_t b = f57[ch - 32u][r];
            for (uint32_t k = 0; k < 5u; k++) if (b & (16u >> k)) { uint32_t k0 = k; while (k + 1u < 5u && (b & (16u >> (k + 1u)))) k++;
                rect(x + (int32_t)k0, y + (int32_t)r, (int32_t)(k - k0 + 1u), 1, fg); } }
    }
}
static void stxt_trans(const Font *f, int32_t x, int32_t y, const char *s, uint32_t fg)   /* transparent text: no background box */
{
    for (; *s; s++, x += f->w) {
        uint32_t ch = (uint8_t)*s - f->first, a, b, i = 0, acc = 0, left = 0, nib = 0;
        const uint8_t *p;
        if (ch >= f->count) continue;
        a = f->lead[ch]; p = f->bits + f->off[ch]; b = a + *p++;
        for (uint32_t py = 0; py < f->h; py++) {
            int32_t run = -1;
            for (uint32_t px = 0; px <= f->w; px++) {
                uint32_t ink = 0;
                if (px < f->w) { if (!left) { acc = i >= a && i < b ? font_packed_byte(f, p, &nib) : 0u; i++; left = 4; } ink = ((acc >> 6) & 3u) >= 2u; acc <<= 2; left--; }
                if (ink && run < 0) run = (int32_t)px;
                if (!ink && run >= 0) { rect(x + run, y + (int32_t)py, (int32_t)px - run, 1, fg); run = -1; }
            }
        }
    }
}
static void map_pt(void *ctx, int32_t x, int32_t y, uint32_t first)
{
    MapPen *p = (MapPen *)ctx; int32_t sx = map_sx(x, g_zm), sy = map_sy(y, g_zm);
    if (first) { p->fx = sx; p->fy = sy; }
    else { mline(p->px, p->py, sx, sy, p->c);
        if (p->thick) { mline(p->px + 1, p->py, sx + 1, sy, p->c); mline(p->px, p->py + 1, sx, sy + 1, p->c); } }   /* v0.4: major roads 2 px */
    p->px = sx; p->py = sy;
}
static void map_marker(void)                       /* own position = own official APRS symbol (16x16, centred on the fix) */
{
    int32_t qx, qy, x, y, pla, plo;
    if (!map_n || !cur_pos(&pla, &plo)) return;
    ub_map_project(&maps[map_i], pla, plo, &qx, &qy);
    x = map_sx(qx, g_zm); y = map_sy(qy, g_zm);
    if (mk_have && (x != mk_x || y != mk_y) && mk_x - 8 >= SX && mk_x + 8 < SR && mk_y - 8 >= MAP_Y0 && mk_y + 8 < MAP_Y1) {
        rect(mk_x - 8, mk_y - 8, 16, 16, C_BG); rect(mk_x - 1, mk_y - 1, 2, 2, C_CYAN);   /* breadcrumb */
    }
    mk_have = 0;
    if (x - 8 < SX || x + 8 >= SR || y - 8 < MAP_Y0 || y + 8 >= MAP_Y1) return;
    draw_sym(x - 8, y - 8, sym_index(P.st, P.sc), 1, 0);
    mk_x = x; mk_y = y; mk_have = 1;
}
/* v0.42 GPX route from the web page: external flash 0x1FA000.. (6 sectors), header "UBRT" + lat/lon points */
static void rt_clear(void) { for (uint32_t a = UB_RT_BASE; a < UB_RT_BASE + UB_RT_SIZE; a += UB_SECTOR) ub_fl_erase(&FL, a); }
static uint32_t rt_count(void) { uint8_t h[16]; UbRoute r; fl_read(0, UB_RT_BASE, h, 16); return ub_rt_hdr(h, &r) ? r.n : 0u; }
static void map_route(void)   /* two passes: a background-colour casing first, then a 2 px line in C_BLUE, so the route stands out from every road colour */
{
    uint32_t n = rt_count();
    for (uint32_t pass = 0; pass < 2u && n; pass++) {
        int32_t pt[32], px = 0, py = 0; uint32_t have = 0;
        for (uint32_t i = 0; i < n; i += 16u) {
            uint32_t m = n - i < 16u ? n - i : 16u;
            fl_read(0, UB_RT_BASE + 16u + i * 8u, (uint8_t *)pt, m * 8u);
            for (uint32_t k = 0; k < m; k++) {
                int32_t qx, qy, x, y; ub_map_project(&maps[map_i], pt[2u * k], pt[2u * k + 1u], &qx, &qy);
                x = map_sx(qx, g_zm); y = map_sy(qy, g_zm);
                if (have) {
                    if (!pass) { mline(px - 1, py, x - 1, y, C_BG); mline(px + 2, py, x + 2, y, C_BG); mline(px, py - 1, x, y - 1, C_BG); mline(px + 1, py - 1, x + 1, y - 1, C_BG);
                                 mline(px, py + 1, x, y + 1, C_BG); mline(px + 1, py + 1, x + 1, y + 1, C_BG); }
                    else { mline(px, py, x, y, C_BLUE); mline(px + 1, py, x + 1, y, C_BLUE); }
                }
                px = x; py = y; have = 1;
            }
        }
    }
}
static void map_center_gps(void)
{
    const UbMap *m = &maps[map_i];
    int32_t pla, plo;
    if (cur_pos(&pla, &plo)) { int32_t qx, qy; ub_map_project(m, pla, plo, &qx, &qy);
        if (qx >= 0 && qy >= 0 && qx <= (int32_t)m->w && qy <= (int32_t)m->h) { map_vx = qx; map_vy = qy; return; } }
    map_vx = m->w / 2; map_vy = m->h / 2; map_follow = 0;
}
static void map_enter(void)
{
    if (!map_scanned) { map_scanned = 1; map_n = ub_map_scan(__map_start, 0x0801F000u - (uint32_t)__map_start, maps, 4); map_follow = 1; }
    if (map_n) { if (map_i >= map_n) map_i = 0; map_center_gps(); }
}
static void draw_map(int full)
{
    char t[24]; uint32_t a;
    if (!map_n) {
        if (!full) { status_bar("MAP"); return; }
        lcd_clear(); status_bar("MAP");
        lclr(); lput(0, L_TEXT("No map loaded -", "Keine Karte geladen,")); row(L_TEXT(&F_MED, &F_SML), 120, C_ORNG);
        lclr(); lput(0, L_TEXT("select in web flasher", "im Web-Flasher w\200hlen")); row(&F_SML, 150, C_TEXT);
        lclr(); lput(0, L_TEXT("(Modular Offline Map)", "(Offline-Karte)")); row(&F_SML, 168, C_DIM);
        lclr(); lput(0, L_TEXT("#:next screen OK:menu", "#:weiter  OK:Men\202")); row(&F_SML, 293, C_DIM);
        return;
    }
    g_zm = map_zm();
    if (!full) {                                   /* follow GPS: recenter near the edge, else move the marker */
        if (map_follow && g_fix) { int32_t qx, qy, x, y; ub_map_project(&maps[map_i], g_lati, g_loni, &qx, &qy);
            x = map_sx(qx, g_zm); y = map_sy(qy, g_zm);
            if (x < SX + 30 || x >= SR - 30 || y < MAP_Y0 + 30 || y >= MAP_Y1 - 30) { map_vx = qx; map_vy = qy; full = 1; } }
        if (!full) { status_bar(maps[map_i].name); map_marker(); return; }
    }
    lcd_clear();
    status_bar(maps[map_i].name);
    { static const uint8_t order[5] = { UB_ML_FOREST, UB_ML_MINOR, UB_ML_FED, UB_ML_MOTOR, UB_ML_BORDER };
      for (uint32_t o = 0; o < 5u; o++)
        for (uint32_t li = 0; li < maps[map_i].nlayers; li++) {
            uint32_t ty, cnt; const uint8_t *d, *end = maps[map_i].p + maps[map_i].len; MapPen pen;
            if (!ub_map_layer(&maps[map_i], li, &ty, &cnt, &d) || ty != order[o]) continue;
            if (ty == UB_ML_MINOR && map_z < 2u) continue;
            pen.c = ty == UB_ML_FOREST ? C_GREEN : ty == UB_ML_MINOR ? (theme_now() == 1u ? C_TEXT : C_DIM) : ty == UB_ML_FED ? C_YEL : ty == UB_ML_MOTOR ? C_ORNG : C_PURP;
            pen.thick = ty == UB_ML_MOTOR || ty == UB_ML_FED;
            while (cnt-- && d) { d = ub_map_line(d, end, map_pt, &pen); if (d && ty == UB_ML_FOREST) mline(pen.px, pen.py, pen.fx, pen.fy, pen.c); }
        } }
    { UbLbl box[32]; uint32_t nb = 0, small = map_z < 3u;   /* towns: dots + labels by rank and zoom, never overlapping (v0.4) */
      for (uint32_t li = 0; li < maps[map_i].nlayers; li++) {
        uint32_t ty, cnt, rk; const uint8_t *d, *end = maps[map_i].p + maps[map_i].len;
        if (!ub_map_layer(&maps[map_i], li, &ty, &cnt, &d) || ty != UB_ML_PLACE) continue;
        while (cnt-- && d && nb < 32u) {
            int32_t x, y, sx, sy, lw, lh, lx, ly; char nm[16]; uint32_t n;
            d = ub_map_place(d, end, &x, &y, &rk, nm);
            if (!d || rk > map_z + 1u) continue;
            sx = map_sx(x, g_zm); sy = map_sy(y, g_zm);
            if (sx - 2 < SX || sx + 2 >= SR || sy - 2 < MAP_Y0 || sy + 2 >= MAP_Y1) continue;
            rect(sx - 1, sy - 1, 3, 3, C_TEXT);
            if (map_nolbl || rk > map_z) continue;
            n = slen(nm); lw = small ? (int32_t)n * 6 - 1 : (int32_t)n * F_S8.w; lh = small ? 7 : F_S8.h;
            lx = sx + 4; ly = small ? sy - 9 : sy - F_S8.h;
            if (lx + lw > SR) lx = sx - 4 - lw;
            if (lx < SX || ly < MAP_Y0 || ly + lh > MAP_Y1) continue;
            if (!ub_lbl_place(box, &nb, 32u, lx - 1, ly - 1, lw + 2, lh + 2)) continue;   /* collides with a label already drawn */
            if (small) tiny_trans(lx, ly, nm, C_TEXT); else stxt_trans(&F_S8, lx, ly, nm, C_TEXT);
        }
      } }
    map_route();                                  /* v0.42: uploaded GPX route on top of the map, under the marker */
    mk_have = 0; map_marker();
    if (!g_fix) { rect(MAP_CX - 6, MAP_CY, 13, 1, C_ACCENT); rect(MAP_CX, MAP_CY - 6, 1, 13, C_ACCENT); }
    lclr(); a = lput(0, "Z"); lnum(a, map_z + 1u, 1); rowx(&F_SML, SX, 293, 2, C_DIM, C_BG);   /* zoom | km/mi scale bar | keys */
    { uint32_t px = ub_scale_pick(ub_map_mm_px(maps[map_i].step, g_zm), (int)S.imperial, 40u, t); int32_t x0 = SX + 22;
      rect(SX + 16, 293, 126, 17, C_BG);
      rect(x0, 303, (int32_t)px, 2, C_TEXT); rect(x0, 299, 1, 6, C_TEXT); rect(x0 + (int32_t)px - 1, 299, 1, 6, C_TEXT);
      stxt(&F_SML, x0 + (int32_t)px + 4, 293, t, C_TEXT, C_BG); }
    lclr(); lput(0, map_nolbl ? L_TEXT("5:Lbl+ 0:GPS", "5:Orte+ 0:GPS") : L_TEXT("5:Lbl 0:GPS", "5:Orte 0:GPS")); L[L_TEXT(12,13)] = 0; stxt(&F_SML, SR - 8 * (int32_t)slen(L), 293, L, C_DIM, C_BG);
}
static int map_key(uint32_t k)                                     /* 1 = handled */
{
    int32_t step;
    if (!map_n) return 0;
    g_zm = map_zm(); step = (73 * 256) / g_zm; if (step < 1) step = 1;
    if (k == K_UP && map_z < 6u) map_z++;
    else if (k == K_DOWN && map_z) map_z--;
    else if (k == K_P1 || k == K_P2) { map_i = (map_i + (k == K_P1 ? map_n - 1u : 1u)) % map_n; map_z = 0; map_follow = 1; map_center_gps(); }
    else if (k < 20u && digit_of[k] == 0u) { map_follow = 1; map_center_gps(); }
    else if (k < 20u && digit_of[k] == 5u) { map_nolbl ^= 1u; note(map_nolbl ? L_TEXT("Labels off", "Ortsnamen aus") : L_TEXT("Labels on", "Ortsnamen an")); }
    else if (k < 20u && digit_of[k] == 2u) { map_vy += step; map_follow = 0; }
    else if (k < 20u && digit_of[k] == 8u) { map_vy -= step; map_follow = 0; }
    else if (k < 20u && digit_of[k] == 4u) { map_vx -= step; map_follow = 0; }
    else if (k < 20u && digit_of[k] == 6u) { map_vx += step; map_follow = 0; }
    else return 0;
    draw_map(1);
    return 1;
}

/* ---------------- menu: grouped sections, value subpages, two-line help ---------------- */
enum { MI_PROF, MI_PNAME, MI_CALL, MI_SSID, MI_SYM, MI_COMM, MI_BATT,
       MI_STATXT, MI_OBJNM, MI_ROTN, MI_ROT1, MI_ROT2,
       MI_AUTOB, MI_FREQ, MI_POW, MI_PATH, MI_CSE, MI_ALT, MI_RAD, MI_MINIV, MI_STAND, MI_CDEG, MI_CKMH, MI_CMINS, MI_AMBIG, MI_SBDEF, MI_CSMA, MI_TXD, MI_PKTF,
       MI_BCNMODE, MI_FIXEDIV, MI_PROPP, MI_TSLOT, MI_MICE, MI_TELEM, MI_QSYON, MI_QSYFRQ, MI_QSYTN, MI_QSYOF,
       MI_Z1R, MI_Z1GPS, MI_Z1GRID, MI_Z1LL, MI_Z2R, MI_Z2GPS, MI_Z2GRID, MI_Z2LL,
       MI_Z3N, MI_Z3R, MI_Z3GPS, MI_Z3GRID, MI_Z3LL, MI_Z4N, MI_Z4R, MI_Z4GPS, MI_Z4GRID, MI_Z4LL, MI_ZONEB,
       MI_THEME, MI_COMPASS, MI_DISP, MI_DIMS, MI_BRI, MI_BOOTS, MI_LED, MI_SIDE1, MI_SIDE2, MI_TZ, MI_H12, MI_UNITS, MI_KNOB,
       MI_LOWB, MI_ECO, MI_ECOKEY, MI_GEOIDM, MI_GEOIDO, MI_GPX,
       MI_STATS, MI_HIST, MI_SAVETRIP, MI_ERGPX, MI_LINK, MI_BLE, MI_TGT, MI_RTCLR, MI_RESET, MI_KEYS, MI_ABOUT, MI_N };
#define MI_SOS_CONF 0xFEu
#define MH(g) (0x80u | (g))
static const uint8_t mnav[] = { MH(0), MI_PROF, MI_PNAME, MI_CALL, MI_SSID, MI_SYM, MI_COMM, MI_BATT, MI_STATXT, MI_OBJNM, MI_ROTN, MI_ROT1, MI_ROT2,
    MH(1), MI_AUTOB, MI_FREQ, MI_POW, MI_PATH, MI_CSE, MI_ALT, MI_RAD, MI_MINIV, MI_STAND, MI_CDEG, MI_CKMH, MI_CMINS, MI_AMBIG, MI_SBDEF, MI_CSMA, MI_TXD, MI_PKTF,
           MI_BCNMODE, MI_FIXEDIV, MI_PROPP, MI_TSLOT, MI_MICE, MI_TELEM, MI_QSYON, MI_QSYFRQ, MI_QSYTN, MI_QSYOF,
    MH(2), MI_Z1R, MI_Z1GPS, MI_Z1GRID, MI_Z1LL, MI_Z2R, MI_Z2GPS, MI_Z2GRID, MI_Z2LL,
           MI_Z3N, MI_Z3R, MI_Z3GPS, MI_Z3GRID, MI_Z3LL, MI_Z4N, MI_Z4R, MI_Z4GPS, MI_Z4GRID, MI_Z4LL, MI_ZONEB,
    MH(3), MI_THEME, MI_COMPASS, MI_DISP, MI_DIMS, MI_BRI, MI_BOOTS, MI_LED, MI_SIDE1, MI_SIDE2, MI_TZ, MI_H12, MI_UNITS, MI_KNOB,
    MH(4), MI_LOWB, MI_ECO, MI_ECOKEY, MI_GEOIDM, MI_GEOIDO, MI_GPX,
    MH(5), MI_STATS, MI_HIST, MI_SAVETRIP, MI_ERGPX, MI_LINK, MI_BLE, MI_TGT, MI_RTCLR, MI_RESET, MI_KEYS, MI_ABOUT };
#define MNAV_N ((uint32_t)sizeof mnav)
static const char *const grp_nm[6] = { L_CAT0, L_CAT1, L_CAT2, L_CAT3, L_CAT4, L_CAT5 };
#ifdef UB_HOST
#ifndef UB_LANG_DE
static const char *const mi_lab[MI_N] = { "Profile", "Prof name", "Callsign", "SSID", "APRS symbol", "Comment", "Append batt",
    L_M_STATXT, L_M_OBJNM, L_M_ROTN, L_M_ROT1, L_M_ROT2,
    "Auto beacon", "Freq", "TX power", "Path", "Send CSE/SPD", "Send altitude", "Move radius", "Min interval", "Standstill",
    "Corner angle", "Corner min", L_M_CMINS, L_M_AMBIG, L_M_SBDEF, "Busy lockout", "TX delay", "Packet",
    L_M_BCNMODE, L_M_FIXEDIV, L_M_PROPP, L_M_TSLOT, L_M_MICE, L_M_TELEM, L_M_QSYON, L_M_QSYFRQ, L_M_QSYTN, L_M_QSYOF,
    " rad.", " set GPS", " grid", " lat,lon", " rad.", " set GPS", " grid", " lat,lon",
    "Zone 3 name", " rad.", " set GPS", " grid", " lat,lon", "Zone 4 name", " rad.", " set GPS", " grid", " lat,lon", L_M_ZONEB,
    "Theme", "Compass", "Display off", L_M_DIMS, "Brightness", L_M_BOOTS, L_M_LED, L_M_SIDE1, L_M_SIDE2, "Time zone", "Clock", "Units", "Knob",
    "Low batt", "Eco GPS", L_M_ECOKEY, L_M_GEOIDM, L_M_GEOIDO, "Track log",
    "Statistics", "Trip history", "Save+reset trip", "Erase track", "Cable link GPX", "Bluetooth", "Target", "Clear GPX route", "Factory reset", "Key guide", ("About v" UB_VER) };
#else
static const char *const mi_lab[MI_N] = {
    "Profil", /* MI_PROF */
    "Profilname", /* MI_PNAME */
    "Rufzeichen", /* MI_CALL */
    "SSID", /* MI_SSID */
    "APRS-Symbol", /* MI_SYM */
    "Kommentar", /* MI_COMM */
    "Akku anh\200ngen", /* MI_BATT */
    "Statustext", /* MI_STATXT */
    "Objekt", /* MI_OBJNM */
    "Rot. Kommentare", /* MI_ROTN */
    "Kommentar 2", /* MI_ROT1 */
    "Kommentar 3", /* MI_ROT2 */
    "Auto-Bake", /* MI_AUTOB */
    "Frequenz", /* MI_FREQ */
    "TX power", /* MI_POW */
    "Pfad", /* MI_PATH */
    "Kurs + Tempo", /* MI_CSE */
    "H\201he senden", /* MI_ALT */
    "Strecke", /* MI_RAD */
    "Min-Intervall", /* MI_MINIV */
    "Im Stand", /* MI_STAND */
    "Kurve ab", /* MI_CDEG */
    "Kurventempo", /* MI_CKMH */
    "Kurvenabstand", /* MI_CMINS */
    "Ungenauigkeit", /* MI_AMBIG */
    "SB-Startwerte", /* MI_SBDEF */
    "Kanal pr\202fen", /* MI_CSMA */
    "TX-Vorlauf", /* MI_TXD */
    "Paket", /* MI_PKTF */
    "Modus", /* MI_BCNMODE */
    "Festintervall", /* MI_FIXEDIV */
    "Prop. Pathing", /* MI_PROPP */
    "GPS-Zeitschlitz", /* MI_TSLOT */
    "Mic-E", /* MI_MICE */
    "Telemetrie", /* MI_TELEM */
    "QSY senden", /* MI_QSYON */
    "QSY-Frequenz", /* MI_QSYFRQ */
    "QSY CTCSS-Ton", /* MI_QSYTN */
    "QSY-Ablage", /* MI_QSYOF */
    " Radius", /* MI_Z1R */
    " per GPS", /* MI_Z1GPS */
    " Loc", /* MI_Z1GRID */
    " Lat,Lon", /* MI_Z1LL */
    " Radius", /* MI_Z2R */
    " per GPS", /* MI_Z2GPS */
    " Loc", /* MI_Z2GRID */
    " Lat,Lon", /* MI_Z2LL */
    "Zone 3 Name", /* MI_Z3N */
    " Radius", /* MI_Z3R */
    " per GPS", /* MI_Z3GPS */
    " Loc", /* MI_Z3GRID */
    " Lat,Lon", /* MI_Z3LL */
    "Zone 4 Name", /* MI_Z4N */
    " Radius", /* MI_Z4R */
    " per GPS", /* MI_Z4GPS */
    " Loc", /* MI_Z4GRID */
    " Lat,Lon", /* MI_Z4LL */
    "Bake am Rand", /* MI_ZONEB */
    "Design", /* MI_THEME */
    "Kompass", /* MI_COMPASS */
    "Display aus", /* MI_DISP */
    "Auto-Dimmen", /* MI_DIMS */
    "Helligkeit", /* MI_BRI */
    "Startbild-Dauer", /* MI_BOOTS */
    "Status-LED", /* MI_LED */
    "Taste S1", /* MI_SIDE1 */
    "Taste S2", /* MI_SIDE2 */
    "Zeitzone", /* MI_TZ */
    "Uhr", /* MI_H12 */
    "Einheiten", /* MI_UNITS */
    "Drehknopf", /* MI_KNOB */
    "Akku-Grenze", /* MI_LOWB */
    "Eco-GPS", /* MI_ECO */
    "Eco-Tasten", /* MI_ECOKEY */
    "Geoid", /* MI_GEOIDM */
    "Geoid-Offset", /* MI_GEOIDO */
    "Track-Log", /* MI_GPX */
    "Statistik", /* MI_STATS */
    "Trip-Verlauf", /* MI_HIST */
    "Trip sichern+neu", /* MI_SAVETRIP */
    "Track l\201schen", /* MI_ERGPX */
    "GPX per Kabel", /* MI_LINK */
    "Bluetooth", /* MI_BLE */
    "Ziel", /* MI_TGT */
    "Route l\201schen", /* MI_RTCLR */
    "Werksreset", /* MI_RESET */
    "Tastenhilfe", /* MI_KEYS */
    ("Info v" UB_VER) /* MI_ABOUT */
};
#endif
#endif
/* two lines of help (max 27 characters each) for every selectable item, shown in the footer box */
#ifdef UB_HOST   /* v0.44: readable source of the help texts; the radio carries them packed (tools/mkhelp.py -> ub_help.h) */
#ifndef UB_LANG_DE
static const char *const mi_help[MI_N][2] = {
    { "Active quick profile: name,", "symbol, SSID, radius, power" },
    { "Rename this profile (shown", "on screen), up to 7 chars." },
    { "Your licensed callsign. TX", "stays off until it is set." },
    { "SSID suffix: -9 car, -7 HT,", "-12 bike (per profile)." },
    { "APRS map symbol for this", "profile: Car />, Jogger /[" },
    { "Free text sent after the", "position in every beacon." },
    { "Append battery voltage", "(e.g. 7.9V) to the comment." },
    { "APRS status text (>text)", "sent via S1 or [1] STAT>." },
    { "APRS object name (9 chars)", "sent via S2 or [2] OBJ." },
    { "Rotate through 1 to 3", "comment slots on beacons." },
    { "Second rotating comment", "slot (when Rot >= 2)." },
    { "Third rotating comment", "slot (when Rot = 3)." },
    { "Master switch for automatic", "beacons (PTT still works)." },
    { "IARU region and APRS TX", "channel (incl. Custom)." },
    { "Transmit power step. Lower", "saves battery, Max = reach." },
    { "Digipeater path: how far", "your beacon is relayed." },
    { "Send GPS course and speed", "in beacons, e.g. 090/045." },
    { "Send GPS altitude in each", "beacon as /A=001640 (ft)." },
    { "Beacon after moving this", "far (Smart Beaconing)." },
    { "Shortest time between two", "automatic beacons." },
    { "Beacon when standing still", "every 15 min to 24 h or Off" },
    { "Turn beacon angle (per", "profile). Off = no turns." },
    { "Turn beacons only above", "this speed (per profile)." },
    { "Min seconds before a turn", "beacon (per profile)." },
    { "Position ambiguity (0-4", "digits, per profile)." },
    { "Load recommended SmartB.", "defaults for this profile." },
    { "Listen before TX and wait", "while the channel is busy." },
    { "Flag preamble before data", "so receivers can lock on." },
    { "APRS position format:", "plain, compressed or Mic-E" },
    { "SmartBeacon or simple", "fixed-interval TX mode." },
    { "Interval in Fixed mode:", "30 s up to 30 minutes." },
    { "Reduce digipeater hops on", "most beacons (direct/1/2)." },
    { "GPS-synced second slot", "(0-59 s) or Off." },
    { "Mic-E status code sent in", "destination callsign." },
    { "Send APRS T# telemetry", "every 5/10/20th beacon." },
    { "Prepend WB4APR QSY freq", "info to beacon comment." },
    { "Voice QRG in kHz for QSY,", "e.g. 145450 (T06 OV)." },
    { "Optional CTCSS tone for", "WB4APR QSY comment." },
    { "Optional repeater offset", "for WB4APR QSY comment." },
    { "Quiet radius: no automatic", "beacons inside this circle." },
    { "Set the zone centre to", "your current GPS position." },
    { "Centre from a 4-10 char", "locator. Empty+OK: clear." },
    { "Centre as lat,lon, e.g.", "51.05,4.04. Empty+OK: clear" },
    { "Quiet radius: no automatic", "beacons inside this circle." },
    { "Set the zone centre to", "your current GPS position." },
    { "Centre from a 4-10 char", "locator. Empty+OK: clear." },
    { "Centre as lat,lon, e.g.", "51.05,4.04. Empty+OK: clear" },
    { "Free-text name of zone 3,", "empty = Zone 3 (12 chars)." },
    { "Quiet radius: no automatic", "beacons inside this circle." },
    { "Set the zone centre to", "your current GPS position." },
    { "Centre from a 4-10 char", "locator. Empty+OK: clear." },
    { "Centre as lat,lon, e.g.", "51.05,4.04. Empty+OK: clear" },
    { "Free-text name of zone 4,", "empty = Zone 4 (12 chars)." },
    { "Quiet radius: no automatic", "beacons inside this circle." },
    { "Set the zone centre to", "your current GPS position." },
    { "Centre from a 4-10 char", "locator. Empty+OK: clear." },
    { "Centre as lat,lon, e.g.", "51.05,4.04. Empty+OK: clear" },
    { "Send a beacon when leaving", "a quiet zone (exit only)." },
    { "Colours. Auto Sun: Day by", "day, Night Red after dusk." },
    { "Compass rose: Heading up", "turns the card; North up." },
    { "Backlight turns off after", "this idle time (or never)." },
    { "Dim backlight after idle", "time before screen off." },
    { "Backlight brightness. Lower", "values save battery." },
    { "Custom SPI boot image", "duration (Off or 1-5 s)." },
    { "Disable red TX status LED", "(stealth / car at night)." },
    { "Upper side key S1 action", "(short press)." },
    { "Lower side key S2 (short).", "Hold 3 s = Emergency SOS." },
    { "Local time offset from UTC", "for clock, date and stats." },
    { "Clock format: 24 hours or", "12 hours with am/pm." },
    { "Switch screen units between", "Metric and Imperial." },
    { "Top knob: Screens = turn to", "change screen; lists UP/DN." },
    { "Below this voltage auto", "beacons stop (PTT works)." },
    { "Power the GPS down while", "standing still > 5 min." },
    { "Reset Eco standstill timer", "when any key is pressed." },
    { "Geoid height correction:", "Auto EGM96, Manual or Off." },
    { "Manual geoid height offset", "in metres (e.g. -47 m)." },
    { "Record your track in the", "GPX log (22,185 points)." },
    { "Odometer and current trip;", "0 there resets the trip." },
    { "Browse saved trips: date,", "distance, speed, altitude." },
    { "Store the current trip in", "history, then start anew." },
    { "Delete all recorded GPX", "track points (asks first)." },
    { "Read-only cable link: get", "your GPX on the web page." },
    { "BLE link to the web page:", "config, GPX, flash. GPS off" },
    { "Destination as Maidenhead", "4-10 chars; 0 on Parking." },
    { "Remove the GPX route that", "the web page put on the map" },
    { "Restore all defaults and", "clear stats (asks first)." },
    { "What every key does, one", "page per screen. UP/DN" },
    { "Version, credits, licence", "and flash safety info." },
};
#else
static const char *const mi_help[MI_N][2] = {
    { "Aktives Profil mit Name,", "Symbol, SSID und Leistung." }, /* MI_PROF */
    { "Name dieses Profils,", "h\201chstens 7 Zeichen." }, /* MI_PNAME */
    { "Dein Rufzeichen. Ohne", "wird nicht gesendet." }, /* MI_CALL */
    { "Zahl hinter dem Rufzeichen,", "gilt nur f\202r dieses Profil." }, /* MI_SSID */
    { "Symbol auf der APRS-Karte,", "gilt f\202r dieses Profil." }, /* MI_SYM */
    { "Freier Text, geht mit", "jeder Bake mit." }, /* MI_COMM */
    { "H\200ngt die Akkuspannung an", "den Kommentar (z. B. 7.9V)." }, /* MI_BATT */
    { "APRS-Status, senden mit", "S1 oder [1] STAT>." }, /* MI_STATXT */
    { "APRS-Objekt, 9 Zeichen,", "senden mit S2 oder [2] OBJ." }, /* MI_OBJNM */
    { "1 bis 3 Kommentare im", "Wechsel senden." }, /* MI_ROTN */
    { "Zweiter Text im Wechsel,", "nur bei 2 oder 3 Texten." }, /* MI_ROT1 */
    { "Dritter Text im Wechsel,", "nur bei 3 Texten." }, /* MI_ROT2 */
    { "Schaltet automatische Baken", "ein/aus. PTT geht immer." }, /* MI_AUTOB */
    { "IARU-Region und Frequenz,", "auch eine eigene." }, /* MI_FREQ */
    { "Sendeleistung. Weniger", "schont den Akku." }, /* MI_POW */
    { "Digipeater-Pfad: wie weit", "die Bake weitergeht." }, /* MI_PATH */
    { "Kurs und Tempo mitsenden,", "z. B. 090/045." }, /* MI_CSE */
    { "GPS-H\201he in jeder Bake", "mitsenden (in Fu\206)." }, /* MI_ALT */
    { "Bake nach dieser Strecke", "(SmartBeacon)." }, /* MI_RAD */
    { "K\202rzeste Zeit zwischen", "zwei automatischen Baken." }, /* MI_MINIV */
    { "Bake im Stand, alle", "15 min bis 24 h oder aus." }, /* MI_STAND */
    { "Bake ab dieser Richtungs-", "\200nderung. Aus = keine." }, /* MI_CDEG */
    { "Kurvenbake erst ab", "diesem Tempo." }, /* MI_CKMH */
    { "Mindestzeit bis zur", "n\200chsten Kurvenbake." }, /* MI_CMINS */
    { "Macht die gesendete", "Position absichtlich grob." }, /* MI_AMBIG */
    { "Empfohlene SmartBeacon-", "Werte f\202r dieses Profil." }, /* MI_SBDEF */
    { "H\201rt vor dem Senden und", "wartet, bis frei ist." }, /* MI_CSMA */
    { "Vorlauf vor den Daten,", "damit Empf\200nger mitkommen." }, /* MI_TXD */
    { "APRS-Format: normal,", "komprimiert oder Mic-E." }, /* MI_PKTF */
    { "SmartBeacon oder Senden", "in festem Abstand." }, /* MI_BCNMODE */
    { "Abstand im festen Modus,", "30 s bis 30 min." }, /* MI_FIXEDIV */
    { "Die meisten Baken mit", "weniger Digipeatern senden." }, /* MI_PROPP */
    { "Sendet zu fester Sekunde", "(0-59) nach GPS-Zeit." }, /* MI_TSLOT */
    { "Mic-E-Statuscode im", "Zielrufzeichen." }, /* MI_MICE */
    { "Telemetrie (T#) bei jeder", "5., 10. oder 20. Bake." }, /* MI_TELEM */
    { "Sprachfrequenz vorn in", "den Kommentar schreiben." }, /* MI_QSYON */
    { "Deine Sprachfrequenz in", "kHz, z. B. 145450." }, /* MI_QSYFRQ */
    { "CTCSS-Ton f\202r QSY,", "wenn n\201tig." }, /* MI_QSYTN */
    { "Relais-Ablage f\202r QSY,", "wenn n\201tig." }, /* MI_QSYOF */
    { "Ruhezone: Im Kreis sendet", "das Ger\200t nicht von selbst." }, /* MI_Z1R */
    { "Setzt die Mitte auf deine", "aktuelle GPS-Position." }, /* MI_Z1GPS */
    { "Mitte als Locator, 4-10", "Zeichen. Leer+OK: l\201schen" }, /* MI_Z1GRID */
    { "Mitte als Lat,Lon, z. B.", "51.05,4.04 Leer+OK: l\201sch." }, /* MI_Z1LL */
    { "Ruhezone: Im Kreis sendet", "das Ger\200t nicht von selbst." }, /* MI_Z2R */
    { "Setzt die Mitte auf deine", "aktuelle GPS-Position." }, /* MI_Z2GPS */
    { "Mitte als Locator, 4-10", "Zeichen. Leer+OK: l\201schen" }, /* MI_Z2GRID */
    { "Mitte als Lat,Lon, z. B.", "51.05,4.04 Leer+OK: l\201sch." }, /* MI_Z2LL */
    { "Eigener Name der Zone,", "leer = Zone 3 (12 Zeichen)." }, /* MI_Z3N */
    { "Ruhezone: Im Kreis sendet", "das Ger\200t nicht von selbst." }, /* MI_Z3R */
    { "Setzt die Mitte auf deine", "aktuelle GPS-Position." }, /* MI_Z3GPS */
    { "Mitte als Locator, 4-10", "Zeichen. Leer+OK: l\201schen" }, /* MI_Z3GRID */
    { "Mitte als Lat,Lon, z. B.", "51.05,4.04 Leer+OK: l\201sch." }, /* MI_Z3LL */
    { "Eigener Name der Zone,", "leer = Zone 4 (12 Zeichen)." }, /* MI_Z4N */
    { "Ruhezone: Im Kreis sendet", "das Ger\200t nicht von selbst." }, /* MI_Z4R */
    { "Setzt die Mitte auf deine", "aktuelle GPS-Position." }, /* MI_Z4GPS */
    { "Mitte als Locator, 4-10", "Zeichen. Leer+OK: l\201schen" }, /* MI_Z4GRID */
    { "Mitte als Lat,Lon, z. B.", "51.05,4.04 Leer+OK: l\201sch." }, /* MI_Z4LL */
    { "Sendet eine Bake, wenn du", "eine Ruhezone verl\200sst." }, /* MI_ZONEB */
    { "Farben. Auto-Sonne: tags", "hell, abends Nacht-Rot." }, /* MI_THEME */
    { "Oben ist die Fahrtrichtung", "oder Norden." }, /* MI_COMPASS */
    { "Licht geht nach dieser", "Zeit aus (oder nie)." }, /* MI_DISP */
    { "Wird erst dunkler, bevor", "das Display ausgeht." }, /* MI_DIMS */
    { "Helligkeit des Displays.", "Weniger schont den Akku." }, /* MI_BRI */
    { "So lange steht das eigene", "Startbild (aus, 1-5 s)." }, /* MI_BOOTS */
    { "Rote LED beim Senden", "ein/aus." }, /* MI_LED */
    { "Obere Seitentaste,", "kurz dr\202cken." }, /* MI_SIDE1 */
    { "Untere Seitentaste, kurz.", "3 s halten = SOS." }, /* MI_SIDE2 */
    { "Abstand zu UTC f\202r Uhr,", "Datum und Statistik." }, /* MI_TZ */
    { "Uhrzeit mit 24 Stunden", "oder 12 Stunden (am/pm)." }, /* MI_H12 */
    { "Metrisch (km) oder", "imperial (Meilen)." }, /* MI_UNITS */
    { "Drehen wechselt den", "Schirm, in Listen auf/ab." }, /* MI_KNOB */
    { "Darunter keine Auto-Baken,", "PTT geht weiter." }, /* MI_LOWB */
    { "GPS schl\200ft nach mehr als", "5 min Stillstand." }, /* MI_ECO */
    { "Jede Taste startet die", "5 min von Eco-GPS neu." }, /* MI_ECOKEY */
    { "H\201henkorrektur: Auto,", "Manuell oder Aus." }, /* MI_GEOIDM */
    { "Eigene H\201henkorrektur in", "Metern, z. B. -47 m." }, /* MI_GEOIDO */
    { "Zeichnet deine Strecke", "auf (22.185 Punkte)." }, /* MI_GPX */
    { "Gesamt und aktueller Trip.", "0 setzt den Trip zur\202ck." }, /* MI_STATS */
    { "Gespeicherte Trips mit", "Datum, Strecke und Tempo." }, /* MI_HIST */
    { "Speichert den Trip und", "beginnt einen neuen." }, /* MI_SAVETRIP */
    { "L\201scht alle Trackpunkte", "(fragt vorher nach)." }, /* MI_ERGPX */
    { "GPX per Kabel auf die", "Webseite holen, nur lesen." }, /* MI_LINK */
    { "Verbindung zur Webseite.", "GPS macht solange Pause." }, /* MI_BLE */
    { "Ziel als Locator, 4-10", "Zeichen. Parkplatz: Taste 0" }, /* MI_TGT */
    { "Entfernt die Route von der", "Webseite aus der Karte." }, /* MI_RTCLR */
    { "Setzt alles zur\202ck, auch", "Statistik (fragt nach)." }, /* MI_RESET */
    { "Alle Tasten, eine Seite", "je Bildschirm. AUF/AB" }, /* MI_KEYS */
    { "Version, Dank, Lizenz und", "Flash-Sicherheit." }, /* MI_ABOUT */
};
#endif
#endif
static uint32_t mi, mi_top, settings_dirty, confirm_item, sub_item, sub_i, sub_top;
/* zone items: kind 0 name (zones 3/4 only), 1 radius, 2 set GPS, 3 grid, 4 lat,lon; 9 = not a zone item */
static uint32_t zkind(uint32_t i, uint32_t *z)
{
    if (i >= MI_Z1R && i <= MI_Z2LL) { *z = (i - MI_Z1R) / 4u; return (i - MI_Z1R) % 4u + 1u; }
    if (i >= MI_Z3N && i <= MI_Z4LL) { *z = 2u + (i - MI_Z3N) / 5u; return (i - MI_Z3N) % 5u; }
    *z = 0; return 9u;
}
static uint32_t zone_of(uint32_t i) { uint32_t z; zkind(i, &z); return z; }
static uint32_t zk(uint32_t i) { uint32_t z; return zkind(i, &z); }
static uint32_t edit_is_grid(uint32_t i) { return i == MI_TGT || zk(i) == 3u; }   /* Maidenhead locator fields */
#include "ub_help.h"
static void hz_put(uint32_t k);
static uint32_t hz_into(uint32_t k,uint32_t at);
static void mi_label(uint32_t i, char *o)
{
    hz_put(i);
    uint32_t n = 0; const char *s = L;
    if (zk(i) >= 1u && zk(i) <= 4u) { const char *z = ub_zone_name(&S, zone_of(i)); uint32_t zl = 0; while (z[zl]) zl++;
        if (zl > 6u) { o[n++] = 'Z'; o[n++] = (char)('1' + zone_of(i)); }          /* v0.43: a long zone name would push the value off the row */
        else while (*z && n < 12u) o[n++] = *z++; }
    while (*s && n < 26u) o[n++] = *s++;
    o[n] = 0;
}
static const uint8_t corner_tab[5] = { 0, 20, 30, 45, 60 };
static uint8_t freq_st, freq_pick_r;
static const char *const reg_nm[3] = { "IARU-Region 1", "IARU-Region 2", "IARU-Region 3" };
static const char *const r1_nm[3] = { "144.800", "432.500", "Custom" };
static const char *const r2_nm[4] = { "144.390", "144.930 AR/UY", "145.570 BR", "Custom" };
static const char *const r3_nm[8] = { "144.390 SEA", "144.575 NZ", "144.640 CN", "144.660 JP", "145.175 AU", "431.040 JP", "439.100 AU", "Custom" };
static const char *const *const rf_nm[3] = { r1_nm, r2_nm, r3_nm };
#ifdef UB_HOST
#ifdef UB_LANG_DE
static const char *const reg_desc[3][2] = {
    { "Europa, Afrika, Nahost", "OK: Frequenzen w\x80hlen" },
    { "Nord- und S\x82" "damerika", "OK: Frequenzen w\x80hlen" },
    { "Asien und Ozeanien", "OK: Frequenzen w\x80hlen" },
};
static const char *const r1_desc[3][2] = {
    { "Europa, S\x82" "dafrika", "Hauptfrequenz 2 m" },
    { "Europa, Afrika, Nahost", "APRS auf 70 cm" },
    { "Eigene Frequenz in kHz", "z. B. 144800" },
};
static const char *const r2_desc[4][2] = {
    { "USA, Kanada, Argentinien,", "Uruguay, Mexiko, CO, CL" },
    { "Argentinien, Uruguay", "Weiterer Kanal 2 m" },
    { "Brasilien", "Landeskanal 2 m" },
    { "Eigene Frequenz in kHz", "z. B. 144390" },
};
static const char *const r3_desc[8][2] = {
    { "S\x82" "dostasien: Malaysia,", "Thailand, Indonesien u. a." },
    { "Neuseeland", "Landeskanal 2 m" },
    { "China, Taiwan", "Landeskanal 2 m" },
    { "Japan, 1200 Baud", "Landeskanal 2 m" },
    { "Australien", "Landeskanal 2 m" },
    { "Japan, 1200 Baud", "Landeskanal 70 cm" },
    { "Australien", "Landeskanal 70 cm" },
    { "Eigene Frequenz in kHz", "z. B. 144660" },
};
static const char *const ssid_nm[16] = {
    "Basis", "Zusatz", "Zusatz", "Zusatz", "Fahrrad", "Sonst./App", "Satellit", "Handfunk",
    "Boot", "Mobil/Auto", "IGate", "Ballon", "Tracker", "Wetter", "LKW", "Zusatz"
};
#else
static const char *const reg_desc[3][2] = {
    { "Europe, Africa, Mid. East", "OK: choose frequency" },
    { "North and South America", "OK: choose frequency" },
    { "Asia and Oceania", "OK: choose frequency" },
};
static const char *const r1_desc[3][2] = {
    { "Europe, South Africa", "Main 2 m channel" },
    { "Europe, Africa, Mid. East", "APRS on 70 cm" },
    { "Own frequency in kHz", "e.g. 144800" },
};
static const char *const r2_desc[4][2] = {
    { "USA, Canada, Argentina,", "Uruguay, Mexico, CO, CL" },
    { "Argentina, Uruguay", "Additional 2 m channel" },
    { "Brazil", "National 2 m channel" },
    { "Own frequency in kHz", "e.g. 144390" },
};
static const char *const r3_desc[8][2] = {
    { "Southeast Asia: Malaysia,", "Thailand, Indonesia, more" },
    { "New Zealand", "National 2 m channel" },
    { "China, Taiwan", "National 2 m channel" },
    { "Japan, 1200 baud", "National 2 m channel" },
    { "Australia", "National 2 m channel" },
    { "Japan, 1200 baud", "National 70 cm channel" },
    { "Australia", "National 70 cm channel" },
    { "Own frequency in kHz", "e.g. 144660" },
};
static const char *const ssid_nm[16] = {
    "Primary", "Additional", "Additional", "Additional", "Bike", "Other/App", "Satellite", "Handheld",
    "Boat", "Mobile", "IGate", "Balloon", "Tracker", "Weather", "Truck", "Additional"
};
#endif
static void freq_desc_ref(uint32_t st, uint32_t r, uint32_t k, const char **l1, const char **l2)
{
    if (!st) { *l1 = reg_desc[k % 3u][0]; *l2 = reg_desc[k % 3u][1]; return; }
    if (r == 0u) { *l1 = r1_desc[k % 3u][0]; *l2 = r1_desc[k % 3u][1]; }
    else if (r == 1u) { *l1 = r2_desc[k % 4u][0]; *l2 = r2_desc[k % 4u][1]; }
    else { *l1 = r3_desc[k % 8u][0]; *l2 = r3_desc[k % 8u][1]; }
}
#endif
static uint32_t freq_desc_idx(uint32_t st,uint32_t r,uint32_t k){ return HZ_RADIO+2u*(!st?k%3u:r==0u?3u+k%3u:r==1u?6u+k%4u:10u+k%8u); }
/* Menu option counts: zero means action/editor, Freq depends on IARU region. */
static const uint8_t opt_counts[MI_N] = {
    [MI_PROF] = 4,
    [MI_PATH] = 4,
    [MI_THEME] = 4,
    [MI_TELEM] = 4,
    [MI_ROTN] = 3,
    [MI_GEOIDM] = 3,
    [MI_BOOTS] = 6,
    [MI_SIDE1] = 6,
    [MI_SIDE2] = 6,
    [MI_DIMS] = 5,
    [MI_FIXEDIV] = UB_NFIXED,
    [MI_TSLOT] = 61,
    [MI_MICE] = 7,
    [MI_QSYTN] = UB_NCTCSS,
    [MI_QSYOF] = UB_NQSYOFF,
    [MI_GEOIDO] = 201,
    [MI_BCNMODE] = 2,
    [MI_PROPP] = 2,
    [MI_QSYON] = 2,
    [MI_ZONEB] = 2,
    [MI_LED] = 2,
    [MI_ECOKEY] = 2,
    [MI_STAND] = UB_NSTAND,
    [MI_SSID] = 16,
    [MI_SYM] = UB_NSYM,
    [MI_BATT] = 2,
    [MI_CSE] = 2,
    [MI_ALT] = 2,
    [MI_CSMA] = 2,
    [MI_ECO] = 2,
    [MI_GPX] = 2,
    [MI_H12] = 2,
    [MI_UNITS] = 2,
    [MI_KNOB] = 2,
    [MI_COMPASS] = 2,
    [MI_AUTOB] = 2,
    [MI_BLE] = 2,
    [MI_MINIV] = UB_NMINIV,
    [MI_RAD] = 6,
    [MI_POW] = 5,
    [MI_CDEG] = 5,
    [MI_CMINS] = 5,
    [MI_AMBIG] = 5,
    [MI_Z1R] = 5,
    [MI_Z2R] = 5,
    [MI_Z3R] = 5,
    [MI_Z4R] = 5,
    [MI_DISP] = 5,
    [MI_CKMH] = UB_NCKMH,
    [MI_BRI] = 10,
    [MI_TXD] = 3,
    [MI_PKTF] = 3,
    [MI_TZ] = 53,
    [MI_LOWB] = 15,
};
static uint32_t opt_count(uint32_t i) { return i==MI_FREQ ? ub_reg_nfreq(S.region) : i<MI_N ? opt_counts[i] : 0u; }
/* Simple direct menu values reuse the BLE field descriptor. UI-only runtime actions and transformed values remain explicitly handled. */
static const uint8_t opt_bs[MI_N] = {
    [MI_PROF] = UB_BS_PROF,
    [MI_SSID] = UB_BS_SSID,
    [MI_BATT] = UB_BS_BATT,
    [MI_CSE] = UB_BS_TELCSE,
    [MI_ALT] = UB_BS_TELALT,
    [MI_CSMA] = UB_BS_CSMA,
    [MI_ECO] = UB_BS_ECO,
    [MI_GPX] = UB_BS_GPX,
    [MI_H12] = UB_BS_H12,
    [MI_UNITS] = UB_BS_UNITS,
    [MI_COMPASS] = UB_BS_COMPASS,
    [MI_RAD] = UB_BS_RADIUS,
    [MI_POW] = UB_BS_POWER,
    [MI_PATH] = UB_BS_PATH,
    [MI_AUTOB] = UB_BS_AUTOB,
    [MI_THEME] = UB_BS_THEME,
    [MI_DISP] = UB_BS_DISP,
    [MI_TXD] = UB_BS_TXD,
    [MI_BCNMODE] = UB_BS_BCN_MODE,
    [MI_FIXEDIV] = UB_BS_FIXED_IV,
    [MI_PROPP] = UB_BS_PROP_PATH,
    [MI_TSLOT] = UB_BS_TIMESLOT,
    [MI_MICE] = UB_BS_MICE_MSG,
    [MI_TELEM] = UB_BS_TELEM_IV,
    [MI_QSYON] = UB_BS_QSY_ON,
    [MI_QSYTN] = UB_BS_QSY_TONE,
    [MI_QSYOF] = UB_BS_QSY_OFF,
    [MI_ZONEB] = UB_BS_ZONE_BCN,
    [MI_DIMS] = UB_BS_DIM_S,
    [MI_BOOTS] = UB_BS_BOOT_S,
    [MI_SIDE1] = UB_BS_SIDE1,
    [MI_SIDE2] = UB_BS_SIDE2,
    [MI_GEOIDM] = UB_BS_GEOID_MODE,
};
static uint8_t *opt_byte(uint32_t i) { return i<MI_N && opt_bs[i] ? ub_cfg_simple_byte(&S,opt_bs[i]) : 0; }
static uint32_t opt_get(uint32_t i)
{
    uint8_t *p=opt_byte(i);
    if(p){ uint32_t n=opt_count(i),v=*p; if(v<n)return v;
        if(i==MI_BOOTS)return 3u;
        if(i==MI_TSLOT||i==MI_MICE||i==MI_QSYTN||i==MI_QSYOF||i==MI_GEOIDM)return 0u;
        return v%n; }
    switch (i) {
    case MI_SYM: return sym_index(P.st, P.sc);
    case MI_KNOB: return S.knob_off & 1u;
    case MI_MINIV: return P_MINIV;
    case MI_FREQ: return S.freq_r < ub_reg_nfreq(S.region) ? S.freq_r : 0u;
    case MI_STAND: return P_STAND;
    case MI_CDEG: { uint32_t k = 0; while (k < 5u && corner_tab[k] != P_CDEG) k++; return k % 5u; }
    case MI_CMINS: { uint32_t k = 0; while (k < UB_NCMINS && ub_cmin_s[k] != P_CMINS) k++; return k < UB_NCMINS ? k : 2u; }
    case MI_AMBIG: return P_AMBIG <= 4u ? P_AMBIG : 0u;
    case MI_Z1R: case MI_Z2R: case MI_Z3R: case MI_Z4R: return ub_zone(&S, zone_of(i))->radius_i % 5u;
    case MI_BLE: return ble_on & 1u;
    case MI_CKMH: { uint32_t k = 0; while (k < UB_NCKMH && ub_ckmh[k] != P_CKMH) k++; return k < UB_NCKMH ? k : 3u; }
    case MI_BRI: return S.bright >= 10u && S.bright <= 100u ? S.bright / 10u - 1u : 7u;
    case MI_PKTF: return E.pkt_fmt % 3u;
    case MI_TZ: return (uint32_t)(S.tz_half + 24) % 53u;
    case MI_LOWB: return S.lowbatt_dv >= 60u && S.lowbatt_dv <= 74u ? S.lowbatt_dv - 60u : 8u;
    case MI_ROTN: return S.rot_n >= 1u && S.rot_n <= 3u ? S.rot_n - 1u : 0u;
    case MI_LED: return S.led_off ? 0u : 1u;
    case MI_ECOKEY: return S.eco_key_rst & 1u;
    case MI_GEOIDO: return (uint32_t)((int32_t)S.geoid_off + 100) % 201u;
    default: return 0;
    }
}
static void opt_set(uint32_t i, uint32_t k)
{
    uint8_t *p=opt_byte(i);
    if(p){ *p=(uint8_t)k; if(i==MI_THEME){pal_set(theme_now());if(!bl_dark)bl_on();} settings_dirty=1; return; }
    switch (i) {
    case MI_SYM: P.st = sym_tab[k][0]; P.sc = sym_tab[k][1]; break;
    case MI_KNOB: S.knob_off = (uint8_t)k; break;
    case MI_MINIV: S.p_min_iv_i[S.prof & 3u] = (uint8_t)(k % UB_NMINIV); S.min_iv_i = k <= 1u ? (uint8_t)k : 1u; break;
    case MI_FREQ: { uint8_t b = (uint8_t)(k % ub_reg_nfreq(S.region)); ub_ble_set(&S, UB_BS_FREQR, &b, 1u); } break;
    case MI_STAND: S.p_stand_i[S.prof & 3u] = (uint8_t)k; S.stand_i = (uint8_t)k; break;
    case MI_CDEG: S.p_cdeg[S.prof & 3u] = corner_tab[k % 5u]; S.corner_deg = corner_tab[k % 5u]; break;
    case MI_CMINS: S.p_cmin_s[S.prof & 3u] = ub_cmin_s[k % UB_NCMINS]; break;
    case MI_AMBIG: S.p_ambig[S.prof & 3u] = (uint8_t)(k <= 4u ? k : 0u); break;
    case MI_Z1R: case MI_Z2R: case MI_Z3R: case MI_Z4R: ub_zone(&S, zone_of(i))->radius_i = (uint8_t)k; break;
    case MI_BLE: ble_set(k); return;   /* runtime only: Bluetooth starts Off after every power-on */
    case MI_CKMH: S.p_ckmh[S.prof & 3u] = ub_ckmh[k % UB_NCKMH]; S.corner_kmh = ub_ckmh[k % UB_NCKMH]; break;
    case MI_BRI: S.bright = (uint8_t)((k + 1u) * 10u); bl_on(); break;
    case MI_PKTF: E.pkt_fmt = (uint8_t)k; ext_dirty = 1; break;
    case MI_TZ: S.tz_half = (int8_t)((int32_t)k - 24); break;
    case MI_LOWB: S.lowbatt_dv = (uint8_t)(60u + k); break;
    case MI_ROTN: S.rot_n = (uint8_t)(k + 1u); break;
    case MI_LED: S.led_off = (uint8_t)(k ? 0u : 1u); break;
    case MI_ECOKEY: S.eco_key_rst = (uint8_t)k; break;
    case MI_GEOIDO: S.geoid_off = (int8_t)((int32_t)k - 100); break;
    default: return;
    }
    settings_dirty = 1;
}
static uint32_t opt_num(uint32_t n,const char *suffix) { return lput(lnum(0,n,1),suffix); }
static uint32_t opt_label(uint32_t i, uint32_t k)          /* option text into L, returns its length */
{
    uint32_t a = 0; lclr();
    switch (i) {
    case MI_PROF: a = lput(0, S.p[k & 3u].name); break;
    case MI_SSID: a = lnum(0, k, 1); L[a++] = ' '; a = hz_into(HZ_SSID+(k&15u),a); break;
    case MI_SYM: a = lput(0, sym_nm[k]); L[a++] = ' '; a = lput(a, sym_tab[k]); break;
    case MI_BATT: case MI_CSE: case MI_ALT: case MI_CSMA: case MI_ECO: case MI_GPX: case MI_BLE: a = lput(0, k ? "On" : "Off"); break;
    case MI_H12: a = lput(0, k ? "12h" : "24h"); break;
    case MI_UNITS: a = lput(0, k ? "Imperial mi/mph" : L_TEXT("Metric km/h", "Metrisch km/h")); break;
    case MI_KNOB: a = lput(0, k ? L_OFF : L_TEXT("Screens", "Seiten")); break;
    case MI_MINIV: a = opt_num(ub_min_iv_s[k % UB_NMINIV], " s"); break;
    case MI_COMPASS: a = lput(0, k ? L_TEXT("Heading up", "Fahrt oben") : L_TEXT("North up", "Nord oben")); break;
    case MI_FREQ: {
        uint32_t r = S.region < UB_NREG ? S.region : 0u, n = ub_reg_nfreq(r), idx = k % n;
        if (ub_reg_is_custom(r, idx)) {
            a = lput(0, "Custom "); a = lnum(a, S.custom_f / 100000u, 3); L[a++] = '.'; a = lnum(a, (S.custom_f % 100000u) / 100u, 3);
        } else a = lput(0, rf_nm[r][idx]);
    } break;
    case MI_RAD: a = dist_cmp(0, radius_m[k % 6u]); break;
    case MI_POW: a = lput(0, pow_nm[k % 5u]); break;
    case MI_PATH: a = lput(0, path_nm[k & 3u]); break;
    case MI_STAND: { uint32_t mn = stand_min[k % UB_NSTAND]; if (!mn) a = lput(0, L_OFF); else if (mn < 120u) { a = opt_num(mn, " min"); } else { a = opt_num(mn / 60u, " h"); } } break;
    case MI_CDEG: if (corner_tab[k % 5u]) { a = opt_num(corner_tab[k % 5u], " deg"); } else a = lput(0, L_OFF); break;
    case MI_CMINS: a = opt_num(ub_cmin_s[k % UB_NCMINS], " s"); break;
    case MI_AMBIG: { static const char *const an[5] = { L_EXACT, "1 (ca. 200 m)", "2 (ca. 2 km)", "3 (ca. 19 km)", "4 (ca. 111 km)" }; a = lput(0, an[k % 5u]); } break;
    case MI_AUTOB: a = lput(0, k ? L_TEXT("On (auto beacons)", "Ein") : L_TEXT("Off (PTT only)", "Aus (nur PTT)")); break;
    case MI_Z1R: case MI_Z2R: case MI_Z3R: case MI_Z4R: { uint32_t r = zone_m[k % 5u]; if (!r) a = lput(0, L_OFF); else a = dist_cmp(0, r); } break;
    case MI_THEME: a = lput(0, theme_nm[k & 3u]); break;
    case MI_DISP: if (disp_s[k % 5u]) { a = opt_num(disp_s[k % 5u], " s"); } else a = lput(0, L_TEXT("Never", "Nie")); break;
    case MI_CKMH: a = opt_num(ub_speed10((uint32_t)ub_ckmh[k % UB_NCKMH] * 10u, (int)S.imperial) / 10u, S.imperial ? " mph" : " km/h"); break;
    case MI_BRI: a = opt_num((k + 1u) * 10u, " %"); break;
    case MI_TXD: a = opt_num(txd_ms[k % 3u], " ms"); break;
    case MI_PKTF: a = lput(0, k == 1u ? L_TEXT("Compressed", "Komprimiert") : k == 2u ? "Mic-E" : L_TEXT("Uncompressed", "Unkomprimiert")); break;
    case MI_TZ: { int32_t h = (int32_t)k - 24; a = lput(0, "UTC"); if (h) { L[a++] = h < 0 ? '-' : '+'; if (h < 0) h = -h; a = lnum(a, (uint32_t)h / 2u, 1); if (h & 1) a = lput(a, ":30"); } } break;
    case MI_LOWB: { uint32_t v = 60u + k; a = lnum(0, v / 10u, 1); L[a++] = '.'; a = lnum(a, v % 10u, 1); a = lput(a, " V"); } break;
    case MI_PROPP: case MI_QSYON: case MI_ZONEB: case MI_LED: case MI_ECOKEY: a = lput(0, k ? L_ON : L_OFF); break;
    case MI_ROTN: a = lnum(0, k + 1u, 1); break;
    case MI_BCNMODE: a = lput(0, k ? L_BM_FIXED : L_BM_SMART); break;
    case MI_FIXEDIV: { uint32_t s = ub_fixed_s[k % UB_NFIXED]; if (s < 60u) { a = opt_num(s, " s"); } else { a = opt_num(s / 60u, " min"); } } break;
    case MI_TSLOT: if (!k) a = lput(0, L_OFF); else { a = lput(0, ":"); a = lnum(a, k - 1u, 2); } break;
    case MI_MICE: { static const char *const mn[7] = { "En Route", "In Svc", "Return", "Commit", "Special", "Priority", "Off Duty" }; a = lput(0, mn[k % 7u]); } break;
    case MI_TELEM: { static const char *const tn[4] = { "Off", "1/5", "1/10", "1/20" }; a = lput(0, tn[k & 3u]); } break;
    case MI_QSYTN: if (!k) a = lput(0, L_OFF); else { uint32_t t = ub_ctcss_t10[k % UB_NCTCSS]; a = lnum(0, t / 10u, 1); L[a++] = '.'; a = lnum(a, t % 10u, 1); } break;
    case MI_QSYOF: if (!k) a = lput(0, "Simplex"); else { int32_t ov = ub_qsy_off[k % UB_NQSYOFF]; L[a++] = ov < 0 ? '-' : '+'; a = lnum(a, (uint32_t)(ov < 0 ? -ov : ov), 3); } break;
    case MI_DIMS: if (dim_s[k % 5u]) { a = opt_num(dim_s[k % 5u], " s"); } else a = lput(0, L_OFF); break;
    case MI_BOOTS: if (!k) a = lput(0, L_OFF); else { a = opt_num(k, " s"); } break;
    case MI_SIDE1: case MI_SIDE2: a = lput(0, act_nm[k % 6u]); break;
    case MI_GEOIDM: a = lput(0, k == 1u ? L_GEO_MAN : k == 2u ? L_GEO_OFF : L_GEO_AUTO); break;
    case MI_GEOIDO: { int32_t ov = (int32_t)k - 100; if (ov > 0) L[a++] = '+'; a = lsnum(a, ov); a = lput(a, " m"); } break;
    default: break;
    }
    L[a] = 0; return a;
}
static uint32_t mi_val(uint32_t i, char *o)                 /* value text of a menu row; returns its colour */
{
    uint32_t a = 0, col = C_CYAN;
    if (opt_count(i)) {
        a = opt_label(i, opt_get(i));
        if (i == MI_UNITS) { lclr(); a = lput(0, opt_get(i) ? "Imperial" : L_TEXT("Metric", "Metrisch")); L[a] = 0; }
        if (opt_count(i) == 2u && i != MI_H12 && i != MI_UNITS && i != MI_KNOB && i != MI_MINIV && i != MI_COMPASS && i != MI_BCNMODE) {
            uint32_t on = opt_get(i); col = on ? C_GREEN : C_DIM;
            lclr(); a = lput(0, on ? L_TEXT("[ON]", "[EIN]") : L_TEXT("[OFF]", "[AUS]")); L[a] = 0;
        }
        if (i == MI_AUTOB) { lclr(); a = lput(0, opt_get(i) ? L_TEXT("[ON]", "[EIN]") : L_TEXT("[OFF]", "[AUS]")); L[a] = 0; }
        if (i == MI_BLE && ble_active()) { lclr(); a = lput(0, L_TEXT("Linked", "Aktiv")); L[a] = 0; col = C_BLUE; }
        if (i == MI_SYM) { lclr(); a = lput(0, sym_tab[opt_get(i)]); L[a] = 0; }   /* code only: the pictogram sits beside it */
        if (i == MI_SSID) { lclr(); a = lnum(0, opt_get(i), 1); L[a] = 0; }
        if (i == MI_FREQ) {
            uint32_t f = cur_freq();
            lclr(); a = lput(0, "R"); a = lnum(a, S.region + 1u, 1); L[a++] = ' ';
            a = lnum(a, f / 100000u, 3); L[a++] = '.'; a = lnum(a, (f % 100000u) / 100u, 3); L[a] = 0;
            if (!ub_tx_band_ok(f, S.region)) col = C_RED;
        }
        if (i == MI_AMBIG) { lclr(); uint32_t am = P_AMBIG;
#ifdef UB_LANG_DE
            static const char *const amb_menu[5] = { L_EXACT, "200m", "2km", "19km", "111km" };
            a = lput(0, amb_menu[am % 5u]);
#else
            if (!am) a = lput(0, L_EXACT); else { a = lnum(0, am, 1); L[a++] = ' '; a = lput(a, L_DIGITS); }
#endif
            L[a] = 0; if (am) col = C_ORNG; }
    } else {
        lclr(); col = C_TEXT;
        switch (i) {
        case MI_PNAME: a = lput(0, P.name); break;
        case MI_CALL: a = lput(0, S.call); col = ub_call_valid(S.call) ? C_GREEN : C_ORNG; break;
        case MI_COMM: a = lput(0, P.comment); if (a > L_TEXT(11u,9u)) a = L_TEXT(11u,9u); col = C_DIM; break;   /* v0.43: preview keeps "Comment" complete */
        case MI_Z3N: case MI_Z4N: a = lput(0, ub_zone_name(&S, zone_of(i))); if (a > 7u) a = 7u; col = C_YEL; break;   /* v0.43: preview, full name in the editor */
        case MI_Z1GPS: case MI_Z2GPS: case MI_Z3GPS: case MI_Z4GPS: a = lput(0, ub_zone(&S, zone_of(i))->set ? L_TEXT("set", "ja") : "--"); col = ub_zone(&S, zone_of(i))->set ? C_GREEN : C_DIM; break;
        case MI_Z1GRID: case MI_Z2GRID: case MI_Z3GRID: case MI_Z4GRID: { char g[11]; Zone *z = ub_zone(&S, zone_of(i)); if (z->set) { ub_to_grid10(z->lat, z->lon, g); a = lput(0, g); } else a = lput(0, "-"); } break;
        case MI_Z1LL: case MI_Z2LL: case MI_Z3LL: case MI_Z4LL: a = lput(0, ub_zone(&S, zone_of(i))->set ? L_TEXT("edit", "\200ndern") : "-"); break;
        case MI_TGT: a = lput(0, E.tgt_set ? E.tgt : "-"); col = E.tgt_set ? C_YEL : C_DIM; break;
        case MI_STATXT: a = lput(0, S.status_txt); if (a > L_TEXT(10u,8u)) a = L_TEXT(10u,8u); col = C_DIM; break;
        case MI_OBJNM: a = lput(0, S.obj_name); col = C_YEL; break;
        case MI_ROT1: a = lput(0, S.rot_c[0][0] ? S.rot_c[0] : "-"); if (a > L_TEXT(10u,7u)) a = L_TEXT(10u,7u); col = C_DIM; break;
        case MI_ROT2: a = lput(0, S.rot_c[1][0] ? S.rot_c[1] : "-"); if (a > L_TEXT(10u,7u)) a = L_TEXT(10u,7u); col = C_DIM; break;
        case MI_QSYFRQ: a = lnum(0, S.qsy_freq / 100u, 1); col = C_CYAN; break;
        default: a = lput(0, ">"); col = C_ACCENT; break;
        }
        L[a] = 0;
    }
    for (uint32_t k = 0; k <= a; k++) o[k] = L[k];
    return col;
}
#define MROWS 8u                                  /* v0.4: F_MED (11 x 23) rows, 26 px pitch, 19 columns */
#define MROW_H 26
#define MCOLS 19u
#define MROW_Y(r) (34 + (int32_t)(r) * MROW_H)
static uint32_t hz_into(uint32_t k,uint32_t at) /* packed text k into L at the supplied position */
{
    const uint8_t *p = hz_dat; uint8_t st[16]; uint32_t sp = 0;
    while (k--) while (*p++) { }
    for (;;) {
        uint32_t c;
        if (sp) c = st[--sp]; else { c = *p++; if (!c) break; }
        if (c >= HZ_BASE || c < 32u || c == 127u) { uint32_t r = c >= HZ_BASE ? c - HZ_BASE : c == 127u ? 152u : 120u + c; if (sp < 15u) { st[sp++] = hz_r[r][1]; st[sp++] = hz_r[r][0]; } } else if (at < 30u) L[at++] = (char)c;
    }
    L[at] = 0; return at;
}
static void hz_put(uint32_t k) { (void)hz_into(k,0u); }
static void hz_help(uint32_t k)
{
    rect(SX, 248, SW, 1, C_SEG);
    rect(SX, 249, SW, 43, C_BG);
    hz_put(k); row(&F_SML, 253, C_TEXT);
    hz_put(k + 1u); row(&F_SML, 272, C_TEXT);
}
static void help_box(uint32_t i)                            /* two-line help + key hint, inside the bottom margin */
{
    if (i != MI_ALT) { hz_help(HZ_MI + i * 2u); return; }
    rect(SX, 248, SW, 1, C_SEG);
    rect(SX, 249, SW, 43, C_BG);
    lclr(); lput(0, L_TEXT(ub_alt_help((int)S.imperial, 0), "GPS-H\201he in jeder Bake")); row(&F_SML, 253, C_TEXT);
    lclr(); lput(0, L_TEXT(ub_alt_help((int)S.imperial, 1), S.imperial ? "Anzeige: ft, APRS: Fu\206" : "Anzeige: m, APRS: Fu\206")); row(&F_SML, 272, C_TEXT);
}
/* v0.43: values shown up to 12 chars (was 8). The label is cut so that one gap column stays before the value. */
static void list_row(uint32_t r, const char *lab, const char *val, uint32_t vcol, uint32_t sel)
{
    int32_t y = MROW_Y(r); uint32_t bg = sel ? C_SELR : C_BG, n = slen(val), m;
    if (n > 12u) n = 12u;
    rect(SX, y, 4, MROW_H - 1, sel ? C_ACCENT : C_BG);
    rect(SX + 4, y, 2, MROW_H - 1, bg);
    lclr(); m = 0; while (lab[m] && m + n + (n ? 1u : 0u) < MCOLS) { L[m] = lab[m]; m++; }
    rowx(&F_MED, SX + 6, y + 1, MCOLS, C_TEXT, bg);
    if (n) { char v[13]; for (m = 0; m < n; m++) v[m] = val[m]; v[n] = 0; stxt(&F_MED, SX + 6 + (int32_t)(MCOLS - n) * 11, y + 1, v, vcol, bg); }
    rect(SX + 6 + (int32_t)MCOLS * 11, y, SW - 6 - (int32_t)MCOLS * 11, MROW_H - 1, bg);
}
/* settings: level 0 = the 6 categories only, level 1 = the items of one category */
static uint32_t mlev, mcat;
#ifdef UB_HOST
#ifndef UB_LANG_DE
static const char *const cat_help[6][2] = {
    { "Callsign, SSID, symbol,", "profiles and comment." },
    { "Auto beacon, frequency,", "power, path, Smart Beacon." },
    { "4 quiet zones: Home, Work,", "Zone 3, Zone 4 (no beacon)." },
    { "Theme, compass, backlight,", "clock and units." },
    { "Low battery, Eco GPS and", "the GPX track log." },
    { "Stats, trips, GPX cable,", "BLE, factory reset, About." },
};
#else
static const char *const cat_help[6][2] = {
    { "Rufzeichen, SSID, Symbol,", "Profile und Kommentar." },
    { "Auto-Bake, Frequenz,", "Leistung, Pfad, SmartBeacon" },
    { "4 Ruhezonen: Home, Work,", "Zone 3, Zone 4 (ohne Bake)." },
    { "Design, Kompass, Licht,", "Uhr und Einheiten." },
    { "Akku-Grenze, Eco-GPS und", "GPX-Track-Log." },
    { "Statistik, Trips, GPX,", "Bluetooth, Reset, Info." },
};
#endif
#endif
static void cat_rng(uint32_t c, uint32_t *st, uint32_t *en)
{
    uint32_t j = 0;
    while (j < MNAV_N && mnav[j] != MH(c)) j++;
    *st = ++j;
    while (j < MNAV_N && !(mnav[j] & 0x80u)) j++;
    *en = j;
}
static void draw_menu(int full)
{
    uint32_t cs, ce;
    if (full) lcd_clear();
    if (!mlev) {
        top_bar(L_MENU);
        /* 1-click Avionics Quick-Action strip (keys 1, 2, 3) */
        rect(SX, 34, SW, 22, C_TILE);
        brackets(SX, 34, SW, 22, 5, C_ACCENT);
        lclr(); lput(0, L_QA_BAR); rowx(&F_SML, SX + 10, 36, 25, C_ACCENT, C_TILE);
        for (uint32_t r = 0; r < 6u; r++) {
            int32_t y = 60 + (int32_t)r * MROW_H;
            uint32_t sel = r == mcat, bg = sel ? C_SELR : C_BG;
            rect(SX, y, 4, MROW_H - 1, sel ? C_ACCENT : C_BG);
            rect(SX + 4, y, 2, MROW_H - 1, bg);
            lclr(); lput(0, grp_nm[r]); rowx(&F_MED, SX + 6, y + 1, MCOLS - 1u, C_TEXT, bg);
            stxt(&F_MED, SX + 6 + (int32_t)(MCOLS - 1u) * 11, y + 1, ">", C_ACCENT, bg);
            rect(SX, y + MROW_H - 1, SW, 1, C_SEG);
        }
        rect(SX, 60 + 6 * MROW_H, SW, 248 - (60 + 6 * MROW_H), C_BG);
        hz_help(HZ_CAT + mcat * 2u);
        lclr(); lput(0, L_TEXT("1-3:quick  OK:open  BACK", "1-3:Schnell OK:\201ffnen BACK")); row(&F_SML, 293, C_DIM);
        return;
    }
    cat_rng(mcat, &cs, &ce);
    if (mi < cs || mi >= ce) mi = cs;
    top_bar(grp_nm[mcat]);
    if (mi_top < cs || mi < mi_top) mi_top = mi;
    if (mi >= mi_top + MROWS) mi_top = mi - MROWS + 1u;
    for (uint32_t r = 0; r < MROWS; r++) {
        uint32_t j = mi_top + r; int32_t y = MROW_Y(r);
        if (j >= ce) { rect(SX, y, SW, MROW_H, C_BG); continue; }
        { char lab[32], v[32]; uint32_t col;
          mi_label(mnav[j], lab); col = mi_val(mnav[j], v);
          if (mnav[j] == MI_FIXEDIV && slen(lab) + slen(v) + 1u > MCOLS)
              memcpy(lab, L_TEXT("Interval", "Festinterv."), slen(L_TEXT("Interval", "Festinterv.")) + 1u);
          list_row(r, lab, v, col, j == mi);
          if (mnav[j] == MI_SYM) draw_sym(SX + 172, y + 5, sym_index(P.st, P.sc), 1, 0);   /* official pictogram, left of the code */
          rect(SX, y + MROW_H - 1, SW, 1, C_SEG); }
    }
    help_box(mnav[mi]);
    lclr(); lput(0, L_TEXT("OK:open P1/P2:change BACK", "OK:\201ffnen P1/P2:\200ndern BACK")); row(&F_SML, 293, C_DIM);
}
static void mnav_step(int d)
{
    uint32_t cs, ce; cat_rng(mcat, &cs, &ce);
    if (d > 0) mi = mi + 1u < ce ? mi + 1u : cs; else mi = mi > cs ? mi - 1u : ce - 1u;
}
static uint32_t cyc(uint32_t v, uint32_t n, int d) { return d > 0 ? (v + 1u) % n : (v + n - 1u) % n; }
static void mi_change(uint32_t i, int d)
{
    uint32_t n = opt_count(i);
    if (!n) return;
    opt_set(i, cyc(opt_get(i), n, d));
    draw_menu(i == MI_THEME);
}
/* value subpage: the list of choices, current one marked, OK selects, BACK cancels */
static void draw_sub(int full)
{
    char lab[32];
    uint32_t is_fq = sub_item == MI_FREQ;
    uint32_t n = is_fq ? (freq_st ? ub_reg_nfreq(freq_pick_r) : UB_NREG) : opt_count(sub_item);
    uint32_t cur = is_fq ? (freq_st ? (freq_pick_r == S.region ? S.freq_r : 0xFFu) : S.region) : opt_get(sub_item);
    if (full) lcd_clear();
    if (is_fq) top_bar(freq_st ? reg_nm[freq_pick_r % 3u] : "IARU-REGION");
    else { mi_label(sub_item, lab); top_bar(sub_item == MI_MINIV ? L_TEXT(lab, "Mindestintervall") : sub_item == MI_FIXEDIV ? L_TEXT(lab, "Festes Intervall") : lab); }
    if (sub_i < sub_top) sub_top = sub_i;
    if (sub_i >= sub_top + MROWS) sub_top = sub_i - MROWS + 1u;
    for (uint32_t r = 0; r < MROWS; r++) {
        uint32_t k = sub_top + r; int32_t y = MROW_Y(r);
        if (k >= n) { rect(SX, y, SW, MROW_H, C_BG); continue; }
        char t[32]; uint32_t m = 0;
        if (is_fq) {
            lclr();
            if (!freq_st) lput(0, reg_nm[k % 3u]);
            else if (ub_reg_is_custom(freq_pick_r, k)) {
                uint32_t a = lput(0, "Custom "); a = lnum(a, S.custom_f / 100000u, 3); L[a++] = '.'; lnum(a, (S.custom_f % 100000u) / 100u, 3);
            } else lput(0, rf_nm[freq_pick_r % 3u][k]);
        } else opt_label(sub_item, k);
        t[m++] = k == cur ? '*' : ' '; t[m++] = ' ';
        for (uint32_t q = 0; L[q] && m < (sub_item == MI_SYM ? 16u : MCOLS); q++) t[m++] = L[q];
        t[m] = 0;
        list_row(r, t, "", C_GREEN, k == sub_i);           /* "* " marks the current choice */
        if (sub_item == MI_SYM) draw_sym(SX + 196, y + 5, k, 1, 0);   /* official pictogram next to each choice */
        rect(SX, y + MROW_H - 1, SW, 1, C_BG);
    }
    if (is_fq) {
        uint32_t desc=freq_desc_idx(freq_st,freq_pick_r,sub_i);
        rect(SX, 248, SW, 1, C_SEG); rect(SX, 249, SW, 43, C_BG);
        hz_put(desc); row(&F_SML, 253, C_TEXT);
        hz_put(desc+1u); row(&F_SML, 272, C_TEXT);
    } else if (sub_item == MI_AMBIG) {
        int32_t pla, plo; char pv[20];
        if (!cur_pos(&pla, &plo)) { pla = 48 * 600000 + 222300; plo = 10 * 600000 + 538700; }
        ub_ambig_fmt(pla, plo, (uint8_t)sub_i, pv);
        rect(SX, 248, SW, 1, C_SEG); rect(SX, 249, SW, 43, C_BG);
        lclr(); lput(0, pv); row(&F_SML, 253, C_CYAN);
        lclr();
#ifdef UB_LANG_DE
        lput(0, sub_i == 0u ? "Volle Genauigkeit (+H\x81he)" : sub_i == 1u ? "ca. 200 m (+H\x81he)" : sub_i == 2u ? "ca. 2 km (ohne H\x81he)" : sub_i == 3u ? "ca. 19 km (ohne H\x81he)" : "ca. 111 km (ohne H\x81he)");
#else
        lput(0, sub_i == 0u ? "Full accuracy (with alt)" : sub_i == 1u ? "ca. 200 m (with altitude)" : sub_i == 2u ? "ca. 2 km (no altitude)" : sub_i == 3u ? "ca. 19 km (no altitude)" : "ca. 111 km (no altitude)");
#endif
        row(&F_SML, 272, C_TEXT);
    } else help_box(sub_item);
    lclr(); lput(0, is_fq && freq_st ? L_TEXT("OK:select  BACK:region", "OK:w\200hlen  BACK:Region") : L_TEXT("OK:select  BACK:cancel", "OK:w\200hlen  BACK:abbrechen")); row(&F_SML, 293, C_DIM);
}
static void sub_open(uint32_t i)
{
    sub_item = i;
    if (i == MI_FREQ) { freq_st = 0; freq_pick_r = S.region; sub_i = S.region; sub_top = 0; }
    else { sub_i = opt_get(i); sub_top = sub_i > 4u ? sub_i - 4u : 0u; }
    scr = SC_SUB; draw_sub(1);
}
static void draw_confirm(void)
{
    char lab[32];
    lcd_clear(); top_bar(L_TEXT("CONFIRM", "BEST\203TIGEN"));
    if (confirm_item == MI_SOS_CONF) { lclr(); lput(0, L_TEXT("EMERGENCY SOS?", "NOTRUF SOS?")); row(&F_MED, 80, C_RED); }
    else { mi_label(confirm_item, lab); lclr(); { uint32_t a = lput(0, lab); lput(a, "?"); } row(&F_MED, 80, C_ORNG); }
    lclr(); lput(0, L_TEXT("OK: yes      BACK: no", "OK: Ja       BACK: Nein")); row(&F_SML, 130, C_TEXT);
}
static void draw_about(void)
{
    lcd_clear(); top_bar(L_TEXT("ABOUT", "INFO"));
    lclr(); lput(0, "UV-Beacon32 v" UB_VER); row(&F_MED, 38, C_ACCENT);
    lclr(); lput(0, L_TEXT("APRS-only tracker firmware", "APRS-Tracker-Firmware")); row(&F_SML, 64, C_TEXT);
    lclr(); lput(0, L_TEXT("for the Baofeng UV-32.", "f\202r das Baofeng UV-32.")); row(&F_SML, 81, C_TEXT);
    rect(SX, 101, SW, 1, C_SEG);
    lclr(); lput(0, L_TEXT("HW drivers: WaveX 9.0", "HW-Treiber: WaveX 9.0")); row(&F_SML, 105, C_CYAN);
    lclr(); lput(0, L_TEXT("(GPL-3.0) - thank you!", "(GPL-3.0) - vielen Dank!")); row(&F_SML, 122, C_CYAN);
    lclr(); lput(0, L_TEXT("Licence: GPL-3.0-or-later", "Lizenz: GPL-3.0-or-later")); row(&F_SML, 139, C_TEXT);
    lclr(); lput(0, "(c) 2026 DC7LR"); row(&F_SML, 156, C_DIM);
    rect(SX, 176, SW, 1, C_SEG);
    lclr(); lput(0, "Map: (c) GeoBasis-DE / BKG"); row(&F_SML, 180, C_GREEN);
    lclr(); lput(0, "(2026) dl-de/by-2-0"); row(&F_SML, 197, C_GREEN);
    rect(SX, 217, SW, 1, C_SEG);
    lclr(); lput(0, L_TEXT("FLASH SAFETY", "FLASH-SICHERHEIT")); row(&F_SML, 221, C_ORNG);
    lclr(); lput(0, L_TEXT("Never writes below 0x170000", "Schreibt nie unter 0x170000")); row(&F_SML, 238, C_TEXT);
    lclr(); lput(0, L_TEXT("Factory cal is read-only.", "Werksabgleich: nur lesen.")); row(&F_SML, 255, C_TEXT);
    lclr(); lput(0, "Config v5 (v1-v4 migrated)."); row(&F_SML, 272, C_DIM);
    lclr(); lput(0, L_TEXT("OK/BACK: return", "OK/BACK: zur\202ck")); row(&F_SML, 293, C_DIM);
}
static uint32_t stats_arm, stats_back;
static void draw_stats(void)
{
    UbTrip *t = &ST.T.trip; uint32_t a;
    lcd_clear(); top_bar(L_TEXT("TRIP STATISTICS", "STATISTIK"));
    rect(SX, 36, SW, 18, C_GROUP); lclr(); lput(0, L_TEXT("TOTAL (ODOMETER)", "GESAMT")); rowx(&F_SML, SX + 6, 37, 26, C_ACCENT, C_GROUP);
    lclr(); a = lput(0, L_TEXT("Odometer  ", "Strecke   ")); dist_disp(a, ST.T.odo_m); row(&F_SML, 58, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Beacons   ", "Baken     ")); lnum(a, ST.T.beacons, 1); row(&F_SML, 76, C_TEXT);
    rect(SX, 98, SW, 18, C_GROUP); lclr(); lput(0, L_TEXT("CURRENT TRIP (DAY COUNTER)", "AKTUELLER TRIP")); rowx(&F_SML, SX + 6, 99, 26, C_ACCENT, C_GROUP);
    lclr(); a = lput(0, L_TEXT("Distance ", "Strecke ")); dist_disp(a, t->dist_m); row(&F_SML, 120, C_TEXT);
    lclr(); a = lput(0, "Max "); a = lnum(a, spd_disp(t->max_kmh10) / 10u, 1); a = lput(a, L_TEXT(" Avg ", " Mittel ")); a = lnum(a, spd_disp(ub_trip_avg_kmh10(t)) / 10u, 1); lput(a, S.imperial ? " mph" : " km/h"); row(&F_SML, 138, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Alt ", "H\201he ")); a = alt_num(a, t->alt_min); a = lput(a, ".."); a = alt_num(a, t->alt_max); a = lput(a, " "); lput(a, ub_alt_unit((int)S.imperial)); row(&F_SML, 156, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Up ", "Auf ")); a = alt_disp(a, (int32_t)t->gain_m); a = lput(a, L_TEXT("  Down ", "  Ab ")); alt_disp(a, (int32_t)t->loss_m); row(&F_SML, 174, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Beacons ", "Baken ")); lnum(a, t->beacons, 1); row(&F_SML, 192, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Moving ", "Fahrt ")); a = lnum(a, t->moving_s / 3600u, 1); L[a++] = ':'; a = lnum(a, (t->moving_s / 60u) % 60u, 2);
    a = lput(a, L_TEXT(" Active ", " Aktiv ")); a = lnum(a, t->active_s / 3600u, 1); L[a++] = ':'; lnum(a, (t->active_s / 60u) % 60u, 2); row(&F_SML, 210, C_TEXT);
    lclr(); { char g[7]; a = lput(0, L_TEXT("Grid ", "Locator ")); if (g_fix) { ub_to_grid(g_lati, g_loni, g); lput(a, g); } else lput(a, "------"); } row(&F_SML, 228, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Track points ", "Trackpunkte ")); lnum(a, ub_gpx_count(&FL, &GX), 1); row(&F_SML, 246, C_TEXT);
    lclr(); if (stats_arm) lput(0, L_TEXT("Reset trip? OK/0=yes BACK", "Trip l\201schen? OK/0=Ja BACK")); row(&F_SML, 270, C_ORNG);
    lclr(); lput(0, stats_arm ? L_TEXT("ODO + totals stay", "Gesamtwerte bleiben") : L_TEXT("0/OK:reset trip  BACK", "0/OK:Trip l\201schen  BACK")); row(&F_SML, 293, stats_arm ? C_GREEN : C_DIM);
}
static uint32_t hist_i, hist_n;
static void draw_hist(void)
{
    Hist h; uint32_t a;
    lcd_clear(); top_bar(L_TEXT("TRIP HISTORY", "TRIP-VERLAUF"));
    if (!hist_n || !ub_j_get(&FL, &JH, hist_i, &h, sizeof h)) { lclr(); lput(0, L_TEXT("No saved trips", "Keine Trips")); row(&F_MED, 60, C_DIM); lclr(); lput(0, L_TEXT("BACK: return", "BACK: zur\202ck")); row(&F_SML, 293, C_DIM); return; }
    lclr(); a = lput(0, "Trip "); a = lnum(a, hist_i + 1u, 1); a = lput(a, " of "); lnum(a, hist_n, 1); row(&F_MED, 38, C_ACCENT);
    { uint32_t y, mo, d, hh, mi2, s, wd; ub_civil(h.start + (uint32_t)((int32_t)S.tz_half * 1800), &y, &mo, &d, &hh, &mi2, &s, &wd);
      lclr(); a = lnum(0, d, 2); L[a++] = '.'; a = lnum(a, mo, 2); L[a++] = '.'; a = lnum(a, y, 4); L[a++] = ' '; a = lnum(a, hh, 2); L[a++] = ':'; lnum(a, mi2, 2); row(&F_SML, 68, C_TEXT); }
    lclr(); a = lput(0, L_TEXT("Distance ", "Strecke ")); dist_disp(a, h.dist); row(&F_SML, 90, C_TEXT);
    lclr(); a = lput(0, "Avg "); a = lnum(a, spd_disp(h.avgs) / 10u, 1); a = lput(a, " Max "); lnum(a, spd_disp(h.maxs) / 10u, 1); row(&F_SML, 110, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Alt ", "H\201he ")); a = alt_num(a, h.amin); a = lput(a, ".."); a = alt_num(a, h.amax); a = lput(a, " "); lput(a, ub_alt_unit((int)S.imperial)); row(&F_SML, 130, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Up ", "Auf ")); a = alt_disp(a, (int32_t)h.gain); a = lput(a, L_TEXT(" Down ", " Ab ")); alt_disp(a, (int32_t)h.loss); row(&F_SML, 150, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Beacons ", "Baken ")); lnum(a, h.beacons, 1); row(&F_SML, 170, C_TEXT);
    lclr(); a = lput(0, L_TEXT("Duration ", "Dauer ")); a = lnum(a, h.active / 3600u, 1); L[a++] = ':'; lnum(a, (h.active / 60u) % 60u, 2); row(&F_SML, 190, C_TEXT);
    lclr(); lput(0, L_TEXT("UP/DN: browse  BACK", "AUF/AB: bl\200ttern  BACK")); row(&F_SML, 293, C_DIM);
}
static int save_settings(void)
{
    if (!ub_j_save(&FL, &JS, &S, sizeof S)) { settings_dirty = 1; return 0; }
    settings_dirty = 0;
    if (ext_dirty) { if (!ub_j_save(&FL, &JE, &E, sizeof E)) return 0; ext_dirty = 0; }
    return 1;
}
static void save_stats(void) { ub_j_save(&FL, &JT, &ST, sizeof ST); st_dirty = 0; st_last_save = up_s; }
static void save_trip(void)
{
    Hist h; UbTrip *t = &ST.T.trip;
    memset(&h, 0, sizeof h);
    h.start = t->start_utc; h.dist = t->dist_m; h.moving = t->moving_s; h.active = t->active_s; h.beacons = t->beacons;
    h.maxs = t->max_kmh10; h.avgs = (uint16_t)ub_trip_avg_kmh10(t); h.amin = t->alt_min; h.amax = t->alt_max; h.gain = t->gain_m; h.loss = t->loss_m;
    ub_j_save(&FL, &JH, &h, sizeof h);
    ub_trip_reset(t, utc_now());
    save_stats();
}
static void boot_img_clear(void) { for (uint32_t i = 0; i < UB_BOOT_SECT; i++) ub_fl_erase(&FL, UB_BOOT_BASE + i * UB_SECTOR); }
static void lk_run(void);

/* ---------------- v0.42 key guide: one page per screen, taken from on_key / map_key / edit_key ---------------- */
#ifdef UB_HOST
typedef struct { const char *k, *t; } KeyRow;
#ifndef UB_LANG_DE
static const char *const keys_title[7] = { "KEYS: GLOBAL", "KEYS: TRACKER", "KEYS: SPEEDO", "KEYS: BACK TO CAR", "KEYS: MAP", "KEYS: FM RADIO", "KEYS: MENU" };
#else
static const char *const keys_title[7] = { "TASTEN: ALLGEMEIN", "TASTEN: TRACKER", "TASTEN: TACHO", "TASTEN: PARKPLATZ", "TASTEN: KARTE", "TASTEN: UKW", "TASTEN: MEN\205" };
#endif
#ifndef UB_LANG_DE
static const KeyRow keys_pg[7][13] = {
    { { "#", "next screen" }, { "", "TRK>SPD>PARK>MAP>FM" }, { "*", "theme" }, { "hold *", "key lock on/off" },
      { "OK", "open the menu" }, { "P1", "next profile" }, { "P2", "statistics" }, { "BACK", "screen off" },
      { "any key", "wakes screen first" }, { "PTT", "beacon now" }, { "S2 (3s)", "Emergency SOS" }, { "knob", "screens, list UP/DN" }, { 0, 0 } },
    { { "#", "to Speedo" }, { "OK", "menu" }, { "P1", "next profile" }, { "P2", "statistics" }, { "*", "theme" },
      { "BACK", "screen off" }, { "", "Status, clock, date" }, { "", "compass, locator," }, { "", "speed, position," }, { "", "beacons, trip." }, { 0, 0 } },
    { { "#", "to Back to Car" }, { "OK", "menu" }, { "P1", "next profile" }, { "P2", "statistics" }, { "*", "theme" },
      { "BACK", "screen off" }, { "", "Speed, trip, alt +" }, { "", "profile, time," }, { "", "sunrise, sunset." }, { 0, 0 } },
    { { "0", "Car>Zone 1>Target" }, { "P2", "park here (fix)" }, { "DOWN x2", "clear Car spot" }, { "#", "to Map" }, { "OK", "menu" }, { "P1", "next profile" },
      { "*", "theme" }, { "BACK", "screen off" }, { "", "Arrow + distance" }, { "", "to the goal." }, { 0, 0 } },
    { { "UP/DOWN", "zoom in / out" }, { "P1/P2", "prev / next map" }, { "2/8", "pan north/south" }, { "4/6", "pan west/east" },
      { "0", "back to GPS" }, { "5", "labels on/off" }, { "#", "to FM radio" }, { "OK", "menu" }, { "*", "theme" },
      { "BACK", "screen off" }, { "", "No map: P1/P2 as" }, { "", "on the Tracker" }, { 0, 0 } },
    { { "0", "FM on / off" }, { "UP/DOWN", "tune 0.1 MHz (hold)" }, { "P1/P2", "seek down / up" }, { "8, 9, 1", "type MHz: 945=94.5" },
      { "", "1035 = 103.5" }, { "* 1-4", "recall preset" }, { "* * 1-4", "store preset" }, { "BACK", "cancel / screen off" },
      { "any key", "stops a seek" }, { "#", "to Tracker" }, { "OK", "menu" }, { "", "plays until 0 = off" }, { 0, 0 } },
    { { "UP/DOWN", "group/item (hold)" }, { "OK", "open / run" }, { "P1/P2", "change value" }, { "BACK", "up, saves on exit" },
      { "Subpage", "OK set, BACK undo" }, { "Edit", "multi-tap 2-9" }, { "", "UP/DN delete" }, { "", "OK save BACK undo" }, { "", "*=.  P1=-  P2=," },
      { "Stats", "0/OK x2: reset" }, { "History", "UP/DN older/newer" }, { 0, 0 } } };
#else
static const KeyRow keys_pg[7][13] = {
    { { "#", "n\200chster Schirm" }, { "", "TRK>SPD>PARK>MAP>FM" }, { "*", "Design" }, { "* lang", "Tastensperre" },
      { "OK", "Men\202" }, { "P1", "n\200chstes Profil" }, { "P2", "Statistik" }, { "BACK", "Display aus" },
      { "jede T.", "weckt das Display" }, { "PTT", "Bake senden" }, { "S2 (3s)", "Notruf SOS" }, { "Knopf", "Schirme, Listen" }, { 0, 0 } },
    { { "#", "zum Tacho" }, { "OK", "Men\202" }, { "P1", "n\200chstes Profil" }, { "P2", "Statistik" }, { "*", "Design" },
      { "BACK", "Display aus" }, { "", "Status, Uhr, Datum," }, { "", "Kompass, Locator," }, { "", "Tempo, Position," }, { "", "Baken, Trip." }, { 0, 0 } },
    { { "#", "zum Parkplatz" }, { "OK", "Men\202" }, { "P1", "n\200chstes Profil" }, { "P2", "Statistik" }, { "*", "Design" },
      { "BACK", "Display aus" }, { "", "Tempo, Trip, H\201he," }, { "", "Profil, Uhrzeit," }, { "", "Sonnenauf/-unterg." }, { 0, 0 } },
    { { "0", "Auto>Zone 1>Ziel" }, { "P2", "hier parken (Fix)" }, { "AB 2x", "Parkplatz l\201schen" }, { "#", "zur Karte" }, { "OK", "Men\202" }, { "P1", "n\200chstes Profil" },
      { "*", "Design" }, { "BACK", "Display aus" }, { "", "Pfeil + Entfernung" }, { "", "zum Ziel." }, { 0, 0 } },
    { { "AUF/AB", "Zoom" }, { "P1/P2", "Karte wechseln" }, { "2/8", "Nord/S\202d" }, { "4/6", "West/Ost" },
      { "0", "zur\202ck zum GPS" }, { "5", "Ortsnamen an/aus" }, { "#", "zum UKW-Radio" }, { "OK", "Men\202" }, { "*", "Design" },
      { "BACK", "Display aus" }, { "", "Ohne Karte: P1/P2" }, { "", "wie beim Tracker" }, { 0, 0 } },
    { { "0", "UKW ein/aus" }, { "AUF/AB", "0.1 MHz (halten)" }, { "P1/P2", "Suchlauf ab/auf" }, { "8, 9, 1", "MHz: 945 = 94.5" },
      { "", "1035 = 103.5" }, { "* 1-4", "Sender abrufen" }, { "* * 1-4", "Sender speichern" }, { "BACK", "Abbruch/Display aus" },
      { "jede T.", "stoppt Suchlauf" }, { "#", "zum Tracker" }, { "OK", "Men\202" }, { "", "l\200uft bis 0 = aus" }, { 0, 0 } },
    { { "AUF/AB", "w\200hlen (halten)" }, { "OK", "\201ffnen/ausf\202hren" }, { "P1/P2", "Wert \200ndern" }, { "BACK", "zur\202ck, speichert" },
      { "Auswahl", "OK setzt, BACK Ende" }, { "Eingabe", "mehrfach tippen 2-9" }, { "", "AUF/AB l\201scht" }, { "", "OK sichert" }, { "", "*=.  P1=-  P2=," },
      { "Stat.", "0/OK 2x: l\201schen" }, { "Verlauf", "AUF/AB \200lter/neuer" }, { 0, 0 } } };
#endif
#endif
static uint32_t keys_pg_i;
static void draw_keys(void)
{
    uint32_t pg = keys_pg_i % HZ_PAGES, b = HZ_KEY, i, y = 38; char t[24];
    for (i = 0; i < pg; i++) b += 2u * hz_kn[i];
    hz_put(HZ_KT + pg); for (i = 0; i < 23u && L[i]; i++) t[i] = L[i]; t[i] = 0;
    lcd_clear(); top_bar(t);
    for (i = 0; i < hz_kn[pg] && y + 17u <= 286u; i++, y += 19u) {
        hz_put(b + 2u * i); if (L[0]) stxt(&F_S8, SX, (int32_t)y, L, C_ACCENT, C_BG);
        hz_put(b + 2u * i + 1u); stxt(&F_S8, SX + 64, (int32_t)y, L, C_TEXT, C_BG);
    }
    lclr(); { uint32_t a = lnum(0, keys_pg_i % 7u + 1u, 1); a = lput(a, L_TEXT("/7 UP/DN:page BACK:exit", "/7 AUF/AB:Seite BACK:Ende")); (void)a; } rowx(&F_S8, SX, 293, 27, C_DIM, C_BG);
}

/* ---------------- v0.44 FM broadcast radio: chip, two-wire bus and audio switch as WaveX 9.0
   (RDA5807-type chip on PF4 data / PF5 clock, address 0x60 or 0x22; PA13 low = speaker from the FM chip) ---------------- */
static uint8_t fm_dev, fm_nak, fm_pm, fm_en, fm_seek_d, fm_seek_n, fm_ed[4], fm_seek_k;   /* v0.50.2: key that started the seek, K_NONE = released (0 = not yet, = K_NONE) */
#ifdef UB_HOST
static uint8_t fm_log[16], fm_log_n; static uint32_t fm_inits;            /* host tests: every switch of the audio path */
#endif
static void fm_wait(void) { for (volatile uint32_t i = 0; i < 40u; i++) ; }
static uint32_t fm_byte(uint32_t b)
{
    uint32_t nak;
    for (uint32_t i = 0; i < 8; i++, b <<= 1) { R32(GPIOF + ((b & 0x80u) ? BSRR : BRR)) = FM_SDA; fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait(); R32(GPIOF + BRR) = FM_SCL; fm_wait(); }
    R32(GPIOF + 0x0C) = (R32(GPIOF + 0x0C) & ~(3u << 8)) | (1u << 8);
    R32(GPIOF + MODER) &= ~(3u << 8); fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait();
    nak = (R32(GPIOF + IDR) >> 4) & 1u;
    R32(GPIOF + 0x0C) &= ~(3u << 8); R32(GPIOF + BRR) = FM_SCL; R32(GPIOF + BRR) = FM_SDA; R32(GPIOF + MODER) |= 1u << 8; fm_wait();
    return nak;
}
static void fm_start(void) { R32(GPIOF + BSRR) = FM_SDA; fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait(); R32(GPIOF + BRR) = FM_SDA; fm_wait(); R32(GPIOF + BRR) = FM_SCL; fm_wait(); }
static void fm_stop(void) { R32(GPIOF + BRR) = FM_SDA; fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait(); R32(GPIOF + BSRR) = FM_SDA; fm_wait(); }
#define FM_DEV (fm_dev ? 0x22u : 0x60u)
#define FM_REG2 0xC061u
static void fm_write(uint32_t reg, uint32_t val) { fm_start(); fm_nak = (uint8_t)fm_byte(FM_DEV); fm_byte(reg); fm_byte(val >> 8); fm_byte(val); fm_stop(); }
static uint32_t fm_rbyte(uint32_t last)
{
    uint32_t v = 0;
    R32(GPIOF + MODER) &= ~(3u << 8);
    for (uint32_t i = 0; i < 8; i++) { fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait(); v = (v << 1) | ((R32(GPIOF + IDR) >> 4) & 1u); R32(GPIOF + BRR) = FM_SCL; }
    R32(GPIOF + (last ? BSRR : BRR)) = FM_SDA; R32(GPIOF + MODER) |= 1u << 8;
    fm_wait(); R32(GPIOF + BSRR) = FM_SCL; fm_wait(); R32(GPIOF + BRR) = FM_SCL; fm_wait();
    return v;
}
static uint32_t fm_read(uint32_t reg)
{
    uint32_t v;
    fm_start(); fm_byte(FM_DEV); fm_byte(reg); fm_start(); fm_byte(FM_DEV | 1u);
    v = fm_rbyte(0) << 8; v |= fm_rbyte(1); fm_stop();
    return v;
}
static void fm_audio(uint32_t fm)
{
    R32(GPIOA + (fm ? BRR : BSRR)) = FM_SEL;
#ifdef UB_HOST
    if (fm_log_n < 16u) fm_log[fm_log_n++] = (uint8_t)fm;
#endif
}
static uint32_t fm_freq(void) { return E.fm_f >= 875u && E.fm_f <= 1080u ? E.fm_f : 1000u; }   /* MHz x 10, 87.5-108.0 */
static void fm_save(void) { if (ext_dirty) { ub_j_save(&FL, &JE, &E, sizeof E); ext_dirty = 0; } }
static const uint16_t fm_init_seq[] = { 0x05,0x00EF, 0x07,0x0202, 0x12,0x8660, 0x1B,0x8ADE, 0x36,0x7114, 0x39,0x1A16, 0x3B,0x273C, 0x3C,0x3C41, 0x3D,0x0446, 0x3E,0x1E12, 0x3F,0x1428, 0x43,0x0202 };
static void fm_set(uint32_t quiet)               /* WaveX fm_set: 50 kHz channel index from 65.0 MHz */
{
    uint32_t idx = fm_freq() - 650u;
    fm_write(0x02, quiet ? FM_REG2 & ~0x4000u : FM_REG2);
    if (idx >= 110u) fm_write(0x03, ((idx - 110u) << 6) | 0x18u);
    else { fm_write(0x07, 0x0202); fm_write(0x03, (idx << 6) | 0x1Cu); }
    fm_write(0x05, 0x00EF);
    if (quiet && fm_seek_d) {
        for (uint32_t i = 0; i < 9u; i++) { delay_ms(10); if (fm_seek_key(scan())) return; }   /* v0.50.2: 90 ms settle; the held start key does not cut it short */
    } else delay_ms(60);
    if (!quiet) R32(GPIOC + BSRR) = SPK;
}
static void fm_on(void)
{
    rf_write(0x30, 0x0000);
    fm_audio(1); delay_ms(20);
    fm_dev = 0; fm_write(0x02, 0x0002);
    if (fm_nak) { fm_dev = 1; fm_write(0x02, 0x0002); }   /* second address some chips answer on */
    delay_ms(10); fm_write(0x02, FM_REG2); delay_ms(10);
    for (uint32_t i = 0; i < sizeof fm_init_seq / sizeof fm_init_seq[0]; i += 2) fm_write(fm_init_seq[i], fm_init_seq[i + 1]);
    fm_set(0); fm_run = 1; fm_seek_d = 0;
#ifdef UB_HOST
    fm_inits++;
#endif
}
static void fm_off(void)
{
    R32(GPIOC + BRR) = SPK; fm_write(0x02, FM_REG2 & 0xBFFEu); delay_ms(10); fm_audio(0); fm_run = 0; fm_seek_d = 0; fm_save();
}
static void fm_pause(void) { fm_write(0x02, FM_REG2 & ~0x4000u); R32(GPIOC + BRR) = SPK; fm_audio(0); }   /* before CSMA + TX */
static void fm_on(void);
static void fm_resume(void) { delay_ms(30); fm_on(); }   /* v0.45: after TX a plain unmute left FM silent: set the chip up again (PA13 low, init, stored frequency, SPK on) */
static void fm_tune(uint32_t f) { E.fm_f = (uint16_t)f; ext_dirty = 1; if (fm_run) fm_set(0); }
static uint32_t fm_next(uint32_t up) { uint32_t f = fm_freq(); return up ? (f >= 1080u ? 875u : f + 1u) : (f <= 875u ? 1080u : f - 1u); }
static void draw_fm(int full);
/* v0.50.2: 1 = this scanned key stops the seek. The key that started it (P1/P2) is ignored while still held;
   once it is released (or another key / K_MULTI, e.g. S2 together with the start key, shows up) it stops counting as held. */
static uint32_t fm_seek_key(uint32_t sk)
{
    if (fm_seek_k != K_NONE && fm_seek_k != 0u) {
        if (sk == fm_seek_k) return 0;
        fm_seek_k = K_NONE;
    }
    return sk != K_NONE;
}
static void fm_seek_poll(void)                   /* one 100 kHz step per main loop pass; any key stops it immediately */
{
    uint32_t r, v, sk = scan();
    if (fm_seek_key(sk)) { fm_seek_d = 0; fm_set(0); note(L_SEEK_STOP); k_last = sk; k_stable = 2u; k_swallow = 1; if (sk == K_SIDE1) { k_held = 0; k_sos_t0 = ck_t; k_sos_cd = 0; } else k_held = 1; if (scr == SC_FM && !bl_dark) draw_fm(0); return; }
    E.fm_f = (uint16_t)fm_next(fm_seek_d == 1u); ext_dirty = 1;
    fm_set(1);
    sk = scan();
    if (fm_seek_key(sk)) { fm_seek_d = 0; fm_set(0); note(L_SEEK_STOP); k_last = sk; k_stable = 2u; k_swallow = 1; if (sk == K_SIDE1) { k_held = 0; k_sos_t0 = ck_t; k_sos_cd = 0; } else k_held = 1; if (scr == SC_FM && !bl_dark) draw_fm(0); return; }
    r = fm_read(0x0B); v = (r >> 9) & 0x7Fu;
    if (((r & 0x100u) && v >= 16u) || ++fm_seek_n >= 206u) { fm_seek_d = 0; fm_set(0); }   /* v0.52.0: require FM_TRUE >= 16 (no noisy pure-RSSI stop) */
    if (scr == SC_FM && !bl_dark) draw_fm(0);
}
static uint32_t fm_ftxt(uint32_t a, uint32_t f) { a = lnum(a, f / 10u, 1); L[a++] = '.'; return lnum(a, f % 10u, 1); }
static void draw_fm(int full)
{
    uint32_t a, f = fm_freq(), v = fm_run ? (fm_read(0x0B) >> 9) & 0x7Fu : 0u, i;
    if (full) lcd_clear();
    status_bar(L_TEXT("FM RADIO", "UKW-RADIO"));
    lclr(); fm_ftxt(0, f);
    rect(SX, 44, SW, 56, C_BG);
    stxt(&F_BIG, SX + 4, 46, L, fm_run ? C_TEXT : C_DIM, C_BG);
    stxt(&F_MED, SX + 160, 76, "MHz", C_DIM, C_BG);
    rect(SX, 110, SW, 8, C_TILE); rect(SX, 110, (int32_t)(v > 60u ? 60u : v) * SW / 60, 8, C_GREEN);
    lclr();
    if (fm_en) { a = lput(0, L_TEXT("Type: ", "Eingabe: ")); for (i = 0; i < fm_en; i++) L[a++] = (char)('0' + fm_ed[i]); a = lput(a, L_TEXT("_ BACK:cancel", "_ BACK:Abbruch")); }
    else if (fm_pm) lput(0, fm_pm == 1u ? L_TEXT("1-4 recall, *: store", "1-4 abrufen, *: speichern") : L_TEXT("Store to preset 1-4", "Speichern auf 1-4"));
    else if (fm_seek_d) lput(0, L_TEXT("Seeking... key: stop", "Suche... Taste: Stopp"));
    else lput(0, fm_run ? L_TEXT("ON    0: off", "EIN   0: aus") : L_TEXT("OFF   0: on", "AUS   0: ein"));
    row(L_TEXT(&F_MED, &F_SML), 128, fm_en || fm_pm ? C_ORNG : fm_run ? C_GREEN : C_DIM);
    for (i = 0; i < 4u; i++) {
        lclr(); L[0] = (char)('1' + i); L[1] = ' ';
        if (E.fm_pre[i] >= 875u && E.fm_pre[i] <= 1080u) fm_ftxt(2, E.fm_pre[i]); else lput(2, "--.-");
        rowx(&F_SML, SX + (int32_t)(i & 1u) * 112, 164 + (int32_t)(i >> 1) * 22, 13, E.fm_pre[i] == f ? C_ACCENT : C_TEXT, C_BG);
    }
    lclr(); lput(0, L_TEXT("UP/DN 0.1 MHz  P1/P2 seek", "AUF/AB 0.1 MHz P1/P2 Suche")); row(&F_SML, 220, C_DIM);
    lclr(); lput(0, L_TEXT("8,9,1: type MHz *: presets", "8,9,1: MHz  *: Speicher")); row(&F_SML, 240, C_DIM);
    lclr(); lput(0, L_TEXT("BACK: screen off, FM plays", "BACK: Display aus, UKW an")); row(&F_SML, 260, C_DIM);
    footer();
}
static uint32_t fm_key(uint32_t k)               /* FM screen keys; 0: not used here (OK, BACK as everywhere) */
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu, f, i;
    if (fm_seek_d) { fm_seek_d = 0; fm_set(0); }
    else if (fm_en) {
        if (d < 10u) {
            fm_ed[fm_en++] = (uint8_t)d;
            if (fm_en == (fm_ed[0] == 1u ? 4u : 3u)) {
                for (f = 0, i = 0; i < fm_en; i++) f = f * 10u + fm_ed[i];
                fm_en = 0;
                if (f >= 875u && f <= 1080u) fm_tune(f); else note(L_TEXT("87.5-108.0 MHz only", "Nur 87.5-108.0 MHz"));
            }
        } else fm_en = 0;                        /* BACK or any other key cancels */
    } else if (fm_pm) {
        if (k == K_STAR && fm_pm == 1u) fm_pm = 2;
        else if (d >= 1u && d <= 4u) {
            if (fm_pm == 2u) { E.fm_pre[d - 1u] = (uint16_t)fm_freq(); ext_dirty = 1; fm_save(); note(L_TEXT("Preset stored", "Sender gespeichert")); }
            else if (E.fm_pre[d - 1u] >= 875u && E.fm_pre[d - 1u] <= 1080u) fm_tune(E.fm_pre[d - 1u]);
            else note(L_TEXT("Preset empty", "Speicher leer"));
            fm_pm = 0;
        } else fm_pm = 0;
    }
    else if (d == 0u) { if (fm_run) fm_off(); else fm_on(); }
    else if (d == 8u || d == 9u || d == 1u) { fm_ed[0] = (uint8_t)d; fm_en = 1; }
    else if (d < 10u) note(L_TEXT("Type 8, 9 or 1 first", "Zuerst 8, 9 oder 1"));
    else if (k == K_UP || k == K_DOWN) fm_tune(fm_next(k == K_UP));
    else if (k == K_P1 || k == K_P2) { if (fm_run) { fm_seek_d = k == K_P2 ? 1u : 2u; fm_seek_n = 0; fm_seek_k = (uint8_t)k; } else note(L_TEXT("FM off: 0 turns it on", "UKW aus: 0 schaltet ein")); }
    else if (k == K_STAR) fm_pm = 1;
    else return 0;
    draw_fm(0);
    return 1;
}
static void rt_clear(void);
static void redraw(int full);
static void mi_ok(uint32_t i)
{
    char b[16];
    if (opt_count(i)) { sub_open(i); return; }
    switch (i) {
    case MI_PNAME: edit_open(i, P.name, 7, 0); break;
    case MI_CALL: edit_open(i, ub_call_valid(S.call) ? S.call : "", 6, 0); break;
    case MI_COMM: edit_open(i, P.comment, 35, 0); break;
    case MI_SBDEF: ub_sb_profile_defaults(&S, S.prof); settings_dirty = 1; note(L_SB_LOADED); draw_menu(0); break;
    case MI_QSYFRQ: ub_utoa(S.qsy_freq / 100u, b, 1); edit_open(i, b, 6, 1); break;
    case MI_STATXT: edit_open(i, S.status_txt, 27, 0); break;
    case MI_OBJNM: edit_open(i, S.obj_name, 9, 0); break;
    case MI_ROT1: edit_open(i, S.rot_c[0], 27, 0); break;
    case MI_ROT2: edit_open(i, S.rot_c[1], 27, 0); break;
    case MI_Z3N: case MI_Z4N: edit_open(i, ub_zone_name(&S, zone_of(i)), UB_ZNAME - 1u, 0); break;
    case MI_Z1GRID: case MI_Z2GRID: case MI_Z3GRID: case MI_Z4GRID: { Zone *z = ub_zone(&S, zone_of(i)); b[0] = 0; if (z->set) ub_to_grid10(z->lat, z->lon, b); edit_open(i, b, 10, 0); } break;
    case MI_TGT: edit_open(i, E.tgt_set ? E.tgt : "", 10, 0); break;
    case MI_RTCLR: confirm_item = i; scr = SC_CONFIRM; draw_confirm(); break;
    case MI_KEYS: keys_pg_i = 0; scr = SC_KEYS; draw_keys(); break;
    case MI_Z1LL: case MI_Z2LL: case MI_Z3LL: case MI_Z4LL: edit_open(i, "", 22, 1); break;
    case MI_Z1GPS: case MI_Z2GPS: case MI_Z3GPS: case MI_Z4GPS:
        if (g_fix) { Zone *z = ub_zone(&S, zone_of(i)); z->lat = g_lati; z->lon = g_loni; z->set = 1; if (!z->radius_i) z->radius_i = 2; settings_dirty = 1; note(L_TEXT("Zone set to GPS", "Zone auf GPS gesetzt")); }
        else note(L_TEXT("No GPS fix", "Kein GPS-Fix"));
        draw_menu(0); break;
    case MI_STATS: stats_arm = 0; stats_back = SC_MENU; scr = SC_STATS; draw_stats(); break;
    case MI_HIST: hist_i = 0; hist_n = ub_j_count(&FL, &JH, sizeof(Hist)); scr = SC_HIST; draw_hist(); break;
    case MI_SAVETRIP: case MI_ERGPX: case MI_RESET: confirm_item = i; scr = SC_CONFIRM; draw_confirm(); break;
    case MI_LINK: lk_run(); redraw(1); break;
    case MI_ABOUT: scr = SC_ABOUT; draw_about(); break;
    default: break;
    }
}
static int32_t parse_dec(const char **pp)      /* "51.02000" -> 1/10000 minutes */
{
    const char *p = *pp; int neg = 0; uint32_t ip = 0, fr = 0, fd = 0;
    if (*p == '-') { neg = 1; p++; }
    while (*p >= '0' && *p <= '9') ip = ip * 10u + (uint32_t)(*p++ - '0');
    if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { if (fd < 6u) { fr = fr * 10u + (uint32_t)(*p - '0'); fd++; } p++; } }
    while (fd < 6u) { fr *= 10u; fd++; }
    *pp = p;
    int32_t u = (int32_t)(ip * 600000u + (uint32_t)(((uint64_t)fr * 600000u) / 1000000u));
    return neg ? -u : u;
}
static void edit_done(void)
{
    uint32_t i = ed_item;
    ed[ed_n] = 0;
    if (i == MI_PNAME && ed_n) { memset(P.name, 0, 8); memcpy(P.name, ed, ed_n); }
    else if (i == MI_CALL) { if (ub_call_valid(ed)) { memset(S.call, 0, 8); memcpy(S.call, ed, ed_n); note(L_TEXT("Callsign set: TX on", "Rufzeichen ok: Senden an")); } else note(L_TEXT("Not a valid callsign", "Rufzeichen ung\202ltig")); }
    else if (i == MI_COMM) { memset(P.comment, 0, sizeof P.comment); memcpy(P.comment, ed, ed_n); }
    else if (i == MI_CFREQ_ED) { const char *p = ed; int32_t v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        uint32_t f = (uint32_t)v * 100u;
        if (ub_tx_band_ok(f, freq_pick_r)) { S.region = freq_pick_r; S.freq_r = (uint8_t)(ub_reg_nfreq(freq_pick_r) - 1u); S.custom_f = f; S.freq_i = 5u; ed_ret_sub = 0; }
        else { note(L_FREQ_BAD); draw_edit(); return; } }
    else if (i == MI_QSYFRQ) { const char *p = ed; int32_t v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        uint32_t f = (uint32_t)v * 100u; if (ub_qsy_band_ok(f)) S.qsy_freq = f; else note("144-148 / 420-450 MHz"); }
    else if (i == MI_STATXT) { memset(S.status_txt, 0, sizeof S.status_txt); memcpy(S.status_txt, ed, ed_n); }
    else if (i == MI_OBJNM && ed_n) { memset(S.obj_name, 0, sizeof S.obj_name); memcpy(S.obj_name, ed, ed_n); }
    else if (i == MI_ROT1) { memset(S.rot_c[0], 0, sizeof S.rot_c[0]); memcpy(S.rot_c[0], ed, ed_n); }
    else if (i == MI_ROT2) { memset(S.rot_c[1], 0, sizeof S.rot_c[1]); memcpy(S.rot_c[1], ed, ed_n); }
    else if (i == MI_Z3N || i == MI_Z4N) ub_zone_name_set(&S, zone_of(i), ed);
    else if (zk(i) == 3u) { int32_t la, lo; Zone *z = ub_zone(&S, zone_of(i));
        if (!ed_n) { z->set = 0; z->lat = z->lon = 0; note(L_TEXT("Position cleared", "Position gel\201scht")); }   /* v0.45: empty + OK clears */
        else if (ub_from_grid_n(ed, &la, &lo)) { z->lat = la; z->lon = lo; z->set = 1; if (!z->radius_i) z->radius_i = 2; } else note(L_TEXT("Grid: 4-10 chars JO21AB12", "Locator: 4-10 Zeichen")); }
    else if (i == MI_TGT) { if (ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)ed, ed_n)) { ext_dirty = 1; note(ed_n ? L_TEXT("Target set: 0 on Parking", "Ziel gesetzt: Parkplatz, 0") : L_TEXT("Target cleared", "Ziel gel\201scht")); } else note(L_TEXT("Grid: 4-10 chars JO21AB12", "Locator: 4-10 Zeichen")); }
    else if (zk(i) == 4u) { const char *p = ed; int32_t la = parse_dec(&p), lo; Zone *z = ub_zone(&S, zone_of(i));
        if (!ed_n) { z->set = 0; z->lat = z->lon = 0; note(L_TEXT("Position cleared", "Position gel\201scht")); }
        else if (*p == ',') { p++; lo = parse_dec(&p); if (la > -54000000 && la < 54000000 && lo > -108000000 && lo < 108000000) { z->lat = la; z->lon = lo; z->set = 1; if (!z->radius_i) z->radius_i = 2; } }
        else note("Format: 51.0500,4.0400"); }
    settings_dirty = 1;
    scr = SC_MENU; draw_menu(1);
}
static int edit_allow_space(uint32_t i)
{
    return i == MI_PNAME || i == MI_COMM || i == MI_ROT1 || i == MI_ROT2 ||
           i == MI_STATXT || i == MI_OBJNM || i == MI_Z3N || i == MI_Z4N;
}
static void edit_info(uint32_t i, const char **ti, const char **l1, const char **l2, const char **ex)
{
#ifdef UB_LANG_DE
    switch (i) {
    case MI_PNAME:    *ti = "Profilname";       *l1 = "Name des Profils, steht";     *l2 = "auf dem Display.";           *ex = "z. B. Wandern"; break;
    case MI_CALL:     *ti = "Rufzeichen";       *l1 = "Dein Rufzeichen ohne SSID.";  *l2 = "Ohne g\x82ltiges kein Senden."; *ex = "z. B. DC7LR"; break;
    case MI_COMM:     *ti = "Kommentar";        *l1 = "Freier Text, geht mit";       *l2 = "jeder Bake mit.";            *ex = "z. B. POTA QRV 145.450"; break;
    case MI_ROT1:     *ti = "Kommentar 2";      *l1 = "Zweiter Text im Wechsel.";    *l2 = "Nur bei 2 oder 3 Texten.";   *ex = "z. B. 73 de DC7LR"; break;
    case MI_ROT2:     *ti = "Kommentar 3";      *l1 = "Dritter Text im Wechsel.";    *l2 = "Nur bei 3 Texten.";          *ex = "z. B. DOK T06"; break;
    case MI_STATXT:   *ti = "Status-Text";      *l1 = "Eigenes Status-Paket,";       *l2 = "ohne Position.";             *ex = "z. B. QRV 145.500"; break;
    case MI_OBJNM:    *ti = "Objekt-Name";      *l1 = "Name auf der APRS-Karte.";    *l2 = "Rufzeichen geht extra mit."; *ex = "z. B. DE-0006 / DL1ABC-P"; break;
    case MI_CFREQ_ED: *ti = "Eigene Freq. kHz"; *l1 = "Eigene Sendefrequenz f\x82r"; *l2 = "APRS, in kHz.";              *ex = "z. B. 144800"; break;
    case MI_QSYFRQ:   *ti = "QSY-Freq. kHz";    *l1 = "Hier bist du in Sprache";     *l2 = "erreichbar.";                *ex = "z. B. 145450"; break;
    case MI_Z3N:      *ti = "Zone 3 Name";      *l1 = "Name deiner Privatzone,";     *l2 = "wird nicht gesendet.";       *ex = "z. B. Garten"; break;
    case MI_Z4N:      *ti = "Zone 4 Name";      *l1 = "Name deiner Privatzone,";     *l2 = "wird nicht gesendet.";       *ex = "z. B. Garten"; break;
    case MI_Z1GRID:   *ti = "Zone 1 Locator";   *l1 = "Mitte der Privatzone.";       *l2 = "Leer + OK l\x81scht sie.";  *ex = "z. B. JO21AB"; break;
    case MI_Z2GRID:   *ti = "Zone 2 Locator";   *l1 = "Mitte der Privatzone.";       *l2 = "Leer + OK l\x81scht sie.";  *ex = "z. B. JO21AB"; break;
    case MI_Z3GRID:   *ti = "Zone 3 Locator";   *l1 = "Mitte der Privatzone.";       *l2 = "Leer + OK l\x81scht sie.";  *ex = "z. B. JO21AB"; break;
    case MI_Z4GRID:   *ti = "Zone 4 Locator";   *l1 = "Mitte der Privatzone.";       *l2 = "Leer + OK l\x81scht sie.";  *ex = "z. B. JO21AB"; break;
    case MI_Z1LL:     *ti = "Zone 1 Lat,Lon";   *l1 = "Mitte in Grad, mit Komma";    *l2 = "getrennt. Leer+OK: l\x81schen"; *ex = "z. B. 51.0500,4.0400"; break;
    case MI_Z2LL:     *ti = "Zone 2 Lat,Lon";   *l1 = "Mitte in Grad, mit Komma";    *l2 = "getrennt. Leer+OK: l\x81schen"; *ex = "z. B. 51.0500,4.0400"; break;
    case MI_Z3LL:     *ti = "Zone 3 Lat,Lon";   *l1 = "Mitte in Grad, mit Komma";    *l2 = "getrennt. Leer+OK: l\x81schen"; *ex = "z. B. 51.0500,4.0400"; break;
    case MI_Z4LL:     *ti = "Zone 4 Lat,Lon";   *l1 = "Mitte in Grad, mit Komma";    *l2 = "getrennt. Leer+OK: l\x81schen"; *ex = "z. B. 51.0500,4.0400"; break;
    case MI_TGT:      *ti = "Ziel-Locator";     *l1 = "Ziel f\x82r Richtung und";   *l2 = "Entfernung (Parken).";       *ex = "z. B. JO21AB"; break;
    default:          *ti = "Eingabe";          *l1 = ""; *l2 = ""; *ex = ""; break;
    }
#else
    switch (i) {
    case MI_PNAME:    *ti = "Profile name";     *l1 = "Name of this profile,";       *l2 = "shown on screen.";           *ex = "e.g. Hiking"; break;
    case MI_CALL:     *ti = "Callsign";         *l1 = "Your callsign, no SSID.";     *l2 = "No TX until it is valid.";   *ex = "e.g. DC7LR"; break;
    case MI_COMM:     *ti = "Comment";          *l1 = "Free text sent with";         *l2 = "every beacon.";              *ex = "e.g. POTA QRV 145.450"; break;
    case MI_ROT1:     *ti = "Comment 2";        *l1 = "Second rotating text.";       *l2 = "Used with 2 or 3 texts.";    *ex = "e.g. 73 de DC7LR"; break;
    case MI_ROT2:     *ti = "Comment 3";        *l1 = "Third rotating text.";        *l2 = "Used with 3 texts.";         *ex = "e.g. DOK T06"; break;
    case MI_STATXT:   *ti = "Status text";      *l1 = "Sent as its own status";      *l2 = "packet, no position.";       *ex = "e.g. QRV 145.500"; break;
    case MI_OBJNM:    *ti = "Object name";      *l1 = "Name on the APRS map.";       *l2 = "Your call is sent anyway.";  *ex = "e.g. DE-0006 / DL1ABC-P"; break;
    case MI_CFREQ_ED: *ti = "Custom freq kHz";  *l1 = "Your own APRS transmit";      *l2 = "frequency in kHz.";          *ex = "e.g. 144800"; break;
    case MI_QSYFRQ:   *ti = "QSY freq kHz";     *l1 = "Where to reach you";          *l2 = "by voice.";                  *ex = "e.g. 145450"; break;
    case MI_Z3N:      *ti = "Zone 3 name";      *l1 = "Name of this quiet zone,";    *l2 = "never transmitted.";         *ex = "e.g. Garden"; break;
    case MI_Z4N:      *ti = "Zone 4 name";      *l1 = "Name of this quiet zone,";    *l2 = "never transmitted.";         *ex = "e.g. Garden"; break;
    case MI_Z1GRID:   *ti = "Zone 1 grid";      *l1 = "Centre of the quiet zone.";   *l2 = "Empty + OK clears it.";      *ex = "e.g. JO21AB"; break;
    case MI_Z2GRID:   *ti = "Zone 2 grid";      *l1 = "Centre of the quiet zone.";   *l2 = "Empty + OK clears it.";      *ex = "e.g. JO21AB"; break;
    case MI_Z3GRID:   *ti = "Zone 3 grid";      *l1 = "Centre of the quiet zone.";   *l2 = "Empty + OK clears it.";      *ex = "e.g. JO21AB"; break;
    case MI_Z4GRID:   *ti = "Zone 4 grid";      *l1 = "Centre of the quiet zone.";   *l2 = "Empty + OK clears it.";      *ex = "e.g. JO21AB"; break;
    case MI_Z1LL:     *ti = "Zone 1 lat,lon";   *l1 = "Centre in degrees. Comma";    *l2 = "between. Empty+OK: clear.";  *ex = "e.g. 51.0500,4.0400"; break;
    case MI_Z2LL:     *ti = "Zone 2 lat,lon";   *l1 = "Centre in degrees. Comma";    *l2 = "between. Empty+OK: clear.";  *ex = "e.g. 51.0500,4.0400"; break;
    case MI_Z3LL:     *ti = "Zone 3 lat,lon";   *l1 = "Centre in degrees. Comma";    *l2 = "between. Empty+OK: clear.";  *ex = "e.g. 51.0500,4.0400"; break;
    case MI_Z4LL:     *ti = "Zone 4 lat,lon";   *l1 = "Centre in degrees. Comma";    *l2 = "between. Empty+OK: clear.";  *ex = "e.g. 51.0500,4.0400"; break;
    case MI_TGT:      *ti = "Target grid";      *l1 = "Target for bearing and";      *l2 = "distance (Parking).";        *ex = "e.g. JO21AB"; break;
    default:          *ti = L_TEXT("EDIT", "EINGABE");             *l1 = ""; *l2 = ""; *ex = ""; break;
    }
#endif
}
static void edit_key(uint32_t k)
{
    uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
    if (k == K_BACK) { if (ed_ret_sub) { ed_ret_sub = 0; scr = SC_SUB; draw_sub(1); } else { scr = SC_MENU; draw_menu(1); } return; }
    if (k == K_OK) { edit_done(); return; }
    if (k == K_UP || k == K_DOWN) { if (ed_n) ed[--ed_n] = 0; ed_lastk = 99; draw_edit(); return; }
    if (ed_mode) {
        char c = d <= 9u ? (char)('0' + d) : k == K_STAR ? '.' : k == K_P1 ? '-' : k == K_P2 ? ',' : 0;
        if (c && ed_n < ed_max) { ed[ed_n++] = c; ed[ed_n] = 0; }
    } else if (d <= 9u) {
        const char *set = t_taps[d];
        if (ed_lastk == d && ed_n && up_s - ed_tap_t < 2u) {
            char cur = ed[ed_n - 1u]; uint32_t j = 0;
            while (set[j] && set[j] != cur) j++;
            ed[ed_n - 1u] = set[j] && set[j + 1u] ? set[j + 1u] : set[0];
        } else if (ed_n < ed_max) { ed[ed_n++] = set[0]; ed[ed_n] = 0; }
        ed_lastk = d; ed_tap_t = up_s;
    } else if (k == K_STAR && ed_n < ed_max && edit_allow_space(ed_item)) { ed[ed_n++] = ' '; ed[ed_n] = 0; }
    draw_edit();
}

/* ---------------- cable link: WaveX's frame format (5A A5 cmd addr3 len2 data CRC16) - read-only ---------------- */
static void lk_run(void)
{
    uint8_t *buf = (uint8_t *)0x20003400u;
    uint32_t frames = 0, idle = 0, r;
    if (ble_on) ble_set(0);                    /* USART1 back on the cable pins */
    lcd_clear(); top_bar(L_TEXT("CABLE LINK", "KABEL"));
    lclr(); lput(0, L_TEXT("Open the UV-Beacon32 page", "\204ffne die Webseite und")); row(&F_SML, 60, C_TEXT);
    lclr(); lput(0, L_TEXT("and click Download GPX.", "klick auf GPX herunterladen")); row(&F_SML, 80, C_TEXT);
    lclr(); lput(0, L_TEXT("BACK: stop", "BACK: beenden")); row(&F_SML, 290, C_DIM);
    R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~(0xFu << 8)) | (1u << 8);
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 20)) | (2u << 20);
    R32(0x40013800u) |= 1u << 2;
    U_ICR = 0x0Fu;
    for (;;) {
        int32_t c = ser_get(16);
        uint32_t cmd, addr, len, crc;
        if (c < 0) { if ((++idle & 15u) == 0 && scan() == K_BACK) break; if (idle > 1200u) break; continue; }
        idle = 0;
        if (c != 0x5A || ser_get(50) != 0xA5) continue;
        for (len = 0; len < 6; len++) { c = ser_get(50); if (c < 0) break; buf[len] = (uint8_t)c; }
        if (len < 6) continue;
        cmd = buf[0]; addr = (uint32_t)buf[1] << 16 | (uint32_t)buf[2] << 8 | buf[3]; len = (uint32_t)buf[4] << 8 | buf[5];
        if (len > 256u) continue;
        for (r = 0; r < len + 2u; r++) { c = ser_get(50); if (c < 0) break; buf[6 + r] = (uint8_t)c; }
        if (r < len + 2u) continue;
        crc = (uint32_t)buf[6 + len] << 8 | buf[7 + len];
        if (crc16x(buf, 6 + len) != crc) { put(0x15); put('C'); continue; }
        frames++;
        if (cmd == 'H') { uint32_t w = xf_wake(), id = xf_id(), s = xf_status(); if (w) hw_release(); put(0x06); put(id >> 16); put(id >> 8); put(id); put(s); }
        else if (cmd == 'V') {                  /* 06 'U' 'B' major minor, then the GPX ring: head sector, head index, sector seq (LE) */
            put(0x06); put('U'); put('B'); put(UB_VER_MAJ); put(UB_VER_MIN);
            put(GX.any); put(GX.head_sect); put(GX.head_idx); put(GX.head_idx >> 8);
            for (uint32_t k = 0; k < 4u; k++) put(GX.sect_seq >> (8u * k));
        }
        else if (cmd == 'Q') { put(0x06); break; }
        else if (cmd == 'R') {
            uint32_t n = (uint32_t)buf[6] << 8 | buf[7];
            if (len == 2u && n - 1u < 256u && addr >= UB_FLASH_MIN && addr + n <= UB_FLASH_END) {
                fl_read(0, addr, buf + 8, n);
                crc = crc16x(buf + 8, n);
                put(0x06); for (r = 0; r < n; r++) put(buf[8 + r]); put(crc >> 8); put(crc);
            } else { put(0x15); put('A'); }
        } else if (cmd == 'I' && len == 0u) { boot_img_clear(); put(0x06); }
        else if (cmd == 'B') {
            if (ub_boot_write_ok(addr, len) && ub_fl_write(&FL, UB_BOOT_BASE + addr, buf + 6, len)) put(0x06);
            else { put(0x15); put('A'); }
        } else { put(0x15); put('F'); }
        if ((frames & 63u) == 0) { lclr(); lnum(0, frames, 1); lput(8, "frames"); row(&F_MED, 140, C_GREEN); }
    }
    lk_ff = 0;
}

/* ---------------- Bluetooth: the UV-32's BLE serial module (WaveX 9.0 hardware notes, docs/BLUETOOTH.md) ----------------
   PC5 high powers the module; USART1 is moved from the cable pins (PA9/PA10) to the module's PB6 (TX) / PB7 (RX), AF0.
   PA14 reads high while a phone/PC is connected. The module bridges BLE service FFE0 / characteristic FFE1 to this
   serial line; its speed differs between units (9600 seen most), so it is hunted like WaveX until a frame checks out.
   Over the link the web page speaks the cable link's frames (5A A5 cmd addr3 len2 data CRC16):
     V version + GPX ring   R read GPX flash (>= 0x170000 only)   C<off,len> read settings (64-byte chunks)
     W<id,value> set one validated field   T<utc[,flags,lat,lon]> time/position sync (v0.41)   S save settings        X<1> beacon now, X<2> restart, X<3,key> press a key   U<len32,crc32> firmware update
   The firmware update is WaveX 9.0's own Bluetooth update (ota_run): copied to RAM, interrupts off, it asks for page
   after page ("N" + 3 hex digits), takes A5 5A page16 + 1024 bytes + CRC32, erases + writes + verifies each page, writes
   the first page (the start address the loader checks) last, checks the CRC32 of the whole image and restarts. The
   loader below 0x08001000 and everything from 0x0801F000 are refused by the routine itself; an update cut off half
   way leaves the loader waiting for the cable (the normal cable flash still works). External flash is never written. */
#define BT_PWR (1u << 5)                           /* PC5, high = on */
static volatile uint8_t bq[128];
static volatile uint32_t bq_w;
static uint32_t bq_r;
static const uint16_t ble_baud[10] = { 96, 48, 24, 192, 144, 384, 576, 288, 1152, 2304 };   /* hundreds of baud, as WaveX */
static void side_act(uint32_t act)
{
    if (act == 0u) do_status();
    else if (act == 1u) do_object();
    else if (act == 2u) { S.prof = (uint8_t)((S.prof + 1u) & 3u); save_settings(); note(P.name); }
    else if (act == 3u) do_beacon(1);
    else if (act == 4u) { S.theme = (uint8_t)((S.theme + 1u) & 3u); pal_set(theme_now()); if (!bl_dark) bl_on(); save_settings(); note(theme_nm[S.theme]); }
    redraw(act == 4u ? 1 : 0);
}
static void on_key(uint32_t k);
void ble_isr(void)
{
    uint32_t st = U_ISR;
    if (st & 0x0Fu) U_ICR = 0x0Fu;
    if (st & 0x20u) { bq[bq_w & 127u] = (uint8_t)U_RDR; bq_w++; }
    if ((st & 0x80u) && (R32(0x40013800u) & 0x80u)) {     /* room to send */
        if (u1q_r != u1q_w) { U_TDR = u1q[u1q_r & 255u]; u1q_r++; }
        else R32(0x40013800u) &= ~0x80u;
    }
}
static uint32_t ble_link(void) { return ble_on && ((R16(GPIOA + IDR) >> 14) & 1u); }
/* v0.50.2: PA14 does not stay high while the UV-32 BLE module is connected, so the session follows valid frames.
   30 s without a valid frame ends it. ck_t (2000 counts/s) when the timer runs, otherwise up_s; either clock reaching 30 s counts. */
static void ble_touch(void) { ble_ok_ck = ck_t; ble_ok_s = up_s; ble_seen = 1; }
static uint32_t ble_idle30(void) { uint32_t lim = ble_auth == 2u ? 90u : 30u; return ble_seen && ((ck_ok && ck_t - ble_ok_ck >= lim * 2000u) || up_s - ble_ok_s >= lim); }
static uint32_t ble_active(void) { return ble_on && ((ble_ok && ble_seen && !ble_idle30()) || ((R16(GPIOA + IDR) >> 14) & 1u)); }
static void u1_speed(uint32_t brr)
{
    R32(0x40013800u) &= ~0x80u; u1q_r = u1q_w;
    for (uint32_t i = 0; i < 300000u && !(U_ISR & 0x40u); i++) { }
    R32(0x40013800u) &= ~1u; R32(0x4001380Cu) = brr; R32(0x40013800u) |= 1u;
}
static uint32_t ble_brr(void) { return cable_brr * 1152u / ble_baud[ble_bi % 10u]; }
static void ble_pins(uint32_t on)                  /* WaveX bt_pins: USART1 on the module's pins (1) or the cable's (0) */
{
    if (on) {
        R32(GPIOB + 0x20) &= ~0xFF000000u;
        R32(GPIOB + PUPDR) = (R32(GPIOB + PUPDR) & ~(0xFu << 12)) | (0x5u << 12);
        R32(GPIOB + MODER) = (R32(GPIOB + MODER) & ~(0xFu << 12)) | (0xAu << 12);
        R32(GPIOA + BRR) = 1u << 9; make_output(GPIOA, 9); make_input_pullup(GPIOA, 10);
    } else {
        R32(GPIOB + BRR) = 1u << 6; make_output(GPIOB, 6); make_input_pullup(GPIOB, 7);
        R32(GPIOA + 0x24) = (R32(GPIOA + 0x24) & ~0xFF0u) | 0x110u;
        R32(GPIOA + MODER) = (R32(GPIOA + MODER) & ~(0xFu << 18)) | (0xAu << 18);
    }
}
static void ble_set(uint32_t on)
{
    on = on ? 1u : 0u;
    if (on == ble_on) return;
    if (on) {
        if (gps_on) gps_stop();                    /* GPS paused while Bluetooth is on (leaves interrupts off) */
        __asm__ volatile("cpsid i");
        R32(GPIOC + BSRR) = BT_PWR; make_output(GPIOC, 5);
        R32(GPIOA + MODER) &= ~(3u << 28);         /* PA14 (link pin): plain input, pulled down */
        R32(GPIOA + PUPDR) = (R32(GPIOA + PUPDR) & ~(3u << 28)) | (2u << 28);
        ble_pins(1); u1q_on = 0; u1_speed(ble_brr()); u1q_on = 1;
        R32(0x20001004u) = (uint32_t)ble_isr; bq_r = bq_w; ble_n = 0; ble_t = ble_rx_t = up_s;
        R32(0x40013800u) |= 0x20u; NVIC_ICPR = 1u << 27; NVIC_ISER = 1u << 27;
        ble_on = 1; ble_auth = 0; ble_seen = 0;
        __asm__ volatile("cpsie i");
    } else {
        for (uint32_t i = 0; i < 200000u && u1q_r != u1q_w; i++) { }
        __asm__ volatile("cpsid i");
        NVIC_ICER = 1u << 27; R32(0x40013800u) &= ~0xA0u; u1q_on = 0; u1q_r = u1q_w;
        R32(0x20001004u) = (uint32_t)u1_drain_isr;
        ble_pins(0); u1_speed(cable_brr);
        R32(GPIOC + BRR) = BT_PWR;                 /* module off */
        ble_on = 0; ble_auth = 0; ble_seen = 0;
        gps_start(); gps_cycle_t = up_s;           /* GPS back (re-enables interrupts) */
    }
}
/* ---- WaveX 9.0 update over Bluetooth (main.c 8133-8330), unchanged apart from names ---- */
#define OTA_RAM 0x20002000u                        /* the routine runs here (4 KB) */
#define OTA_B0  0x20003000u                        /* the new first page, kept until the end */
#define OTA_BUF 0x20003400u                        /* the page coming in */
#define OTA_ATTR __attribute__((section(".ota"), always_inline)) static inline
OTA_ATTR void ota_tx(uint32_t c) { while (!(R32(0x4001381Cu) & 0x80u)) { } R32(0x40013828u) = c; }
OTA_ATTR void ota_hex3(uint32_t v) { for (int32_t sh = 8; sh >= 0; sh -= 4) { uint32_t d = (v >> sh) & 15u; ota_tx(d < 10u ? '0' + d : 'A' - 10u + d); } }
OTA_ATTR int32_t ota_rx(uint32_t ms)
{
    for (;;) {
        uint32_t st = R32(0x4001381Cu);
        if (st & 0x0Fu) R32(0x40013820u) = 0x0Fu;
        if (st & 0x20u) return (int32_t)(R32(0x40013824u) & 0xFFu);
        if (R32(0xE000E010u) & 0x10000u) { if (!ms) return -1; ms--; }
    }
}
OTA_ATTR uint32_t ota_crc(uint32_t c, const volatile uint8_t *p, uint32_t n)
{
    while (n--) { c ^= *p++; for (uint32_t k = 0; k < 8u; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return c;
}
OTA_ATTR uint32_t ota_fwait(void)
{
    for (uint32_t i = 0; i < 0x400000u; i++) { uint32_t st = R32(0x4002200Cu); if (!(st & 1u)) return (st & 0x14u) ? 0u : 1u; }
    return 0;
}
OTA_ATTR uint32_t ota_erase(uint32_t a)
{
    uint32_t ok;
    if (a < 0x08001000u || a >= 0x0801F000u) return 0;   /* never the loader, never past the program area */
    R32(0x4002200Cu) = 0x35u;
    if (!ota_fwait()) return 0;
    R32(0x40022010u) |= 2u; R32(0x40022014u) = a; R32(0x40022010u) |= 0x40u;
    ok = ota_fwait();
    R32(0x40022010u) &= ~2u;
    return ok;
}
OTA_ATTR uint32_t ota_prog(uint32_t a, const volatile uint8_t *p)
{
    volatile uint16_t *f = (volatile uint16_t *)a;
    uint32_t ok = a >= 0x08001000u && a < 0x0801F000u;
    R32(0x4002200Cu) = 0x35u;
    for (uint32_t i = 0; ok && i < 512u; i++) {
        uint32_t v = p[2u * i] | ((uint32_t)p[2u * i + 1u] << 8);
        if (v == 0xFFFFu) continue;
        ok = ota_fwait(); if (!ok) break;
        R32(0x40022010u) |= 1u; f[i] = (uint16_t)v; ok = ota_fwait(); R32(0x40022010u) &= ~1u;
    }
    for (uint32_t i = 0; ok && i < 512u; i++) ok = f[i] == (uint16_t)(p[2u * i] | ((uint32_t)p[2u * i + 1u] << 8));
    return ok;
}
OTA_ATTR void ota_lcd(uint32_t b, uint32_t dc)
{
    R32(GPIOC + BRR) = LCD_CS; R32(GPIOC + (dc ? BSRR : BRR)) = LCD_DC; R32(GPIOC + BRR) = LCD_WR;
    R16(GPIOB + ODR) = (uint16_t)((R16(GPIOB + ODR) & 0x00FFu) | (b << 8));
    __asm__ volatile("nop");
    R32(GPIOC + BSRR) = LCD_WR; R32(GPIOC + BSRR) = LCD_CS;
}
OTA_ATTR void ota_bar(uint32_t w, uint32_t color)   /* progress bar 20..220 x 200..213 (inside the 10 px margin) */
{
    if (!w) return;
    ota_lcd(0x2A, 0); ota_lcd(0, 1); ota_lcd(20, 1); ota_lcd(0, 1); ota_lcd(19u + w, 1);
    ota_lcd(0x2B, 0); ota_lcd(0, 1); ota_lcd(200, 1); ota_lcd(0, 1); ota_lcd(213, 1);
    ota_lcd(0x2C, 0);
    for (uint32_t n = w * 14u; n; n--) { ota_lcd(color >> 8, 1); ota_lcd(color & 0xFFu, 1); }
}
__attribute__((section(".ota"), noinline, used)) void ota_run(uint32_t len, uint32_t crc, uint32_t np, uint32_t step)
{
    volatile uint8_t *b0 = (volatile uint8_t *)OTA_B0, *buf = (volatile uint8_t *)OTA_BUF;
    uint32_t page = 0;
    R32(0x40022000u) &= ~0x10u;
    if (R32(0x40022010u) & 0x80u) { R32(0x40022004u) = 0x45670123u; R32(0x40022004u) = 0xCDEF89ABu; }
    for (;;) {
        volatile uint8_t *dst = page ? buf : b0;
        uint32_t n, want = 0, got;
        int32_t c = -1, prev = -1, lo, hi;
        ota_tx('N'); ota_hex3(page); ota_tx('\n');
        for (;;) { c = ota_rx(1500); if (c < 0 || (prev == 0xA5 && c == 0x5A)) break; prev = c; }
        if (c < 0) continue;
        lo = ota_rx(400); hi = ota_rx(400);
        if (lo < 0 || hi < 0 || (uint32_t)(lo | (hi << 8)) != page) continue;
        for (n = 0; n < 1028u; n++) {
            c = ota_rx(400); if (c < 0) break;
            if (n < 1024u) dst[n] = (uint8_t)c; else want |= (uint32_t)c << (8u * (n - 1024u));
        }
        if (n < 1028u) continue;
        got = ~ota_crc(0xFFFFFFFFu, dst, 1024u);
        if (got != want) continue;
        if (!ota_erase(0x08001000u + (page << 10))) continue;
        if (page && !ota_prog(0x08001000u + (page << 10), dst)) { ota_erase(0x08001000u + (page << 10)); continue; }
        ota_bar(((page + 1u) * step) >> 16, 0x368Bu);
        if (++page < np) continue;
        if (ota_prog(0x08001000u, b0) && ~ota_crc(0xFFFFFFFFu, (const volatile uint8_t *)0x08001000u, len) == crc) {
            ota_tx('D'); ota_tx('\n');
            while (!(R32(0x4001381Cu) & 0x40u)) { }
            for (uint32_t ms = 300; ms; ) if (R32(0xE000E010u) & 0x10000u) ms--;
            R32(0xE000ED0Cu) = 0x05FA0004u;
            for (;;) { }
        }
        ota_tx('E'); ota_tx('\n');
        ota_bar(200, 0x18E3u);
        page = 0;
    }
}
extern const uint32_t __ota_start[], __ota_end[];
static void ota_prep(void) { if (fm_run) fm_off(); if (settings_dirty) save_settings(); }   /* v0.44: FM off before the update */
static void ota_start(uint32_t len, uint32_t crc)
{
    uint32_t np = (len + 1023u) >> 10, step = (200u << 16) / np;
    uint32_t *d = (uint32_t *)OTA_RAM;
    bl_dark = 0; bl_on();
    lcd_clear();
    stxt(&F_MED, 32, 120, L_TEXT("Updating over", "Update per"), C_TEXT, C_BG);
    stxt(&F_MED, 32, 146, "Bluetooth", C_ACCENT, C_BG);
    rect(18, 198, 204, 18, C_TILE); rect(20, 200, 200, 14, C_BG);
    stxt(&F_SML, 20, 236, L_TEXT("Don't turn the radio off", "Bitte nicht ausschalten"), C_ORNG, C_BG);
    stxt(&F_SML, 20, 256, L_TEXT("It restarts by itself", "Startet von selbst neu"), C_DIM, C_BG);
    for (uint32_t i = 0; i < 200000u && u1q_r != u1q_w; i++) { }   /* let the ACK go out */
    for (uint32_t i = 0; i < 200000u && !(U_ISR & 0x40u); i++) { }
    __asm__ volatile("cpsid i");
    R32(0x40013800u) &= ~0xA0u; u1q_on = 0; NVIC_ICER = 0xFFFFFFFFu;
    for (const uint32_t *p = __ota_start; p < __ota_end; p++) *d++ = *p;
    __asm__ volatile("dsb\n isb");
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t))(OTA_RAM + (((uint32_t)ota_run & ~1u) - (uint32_t)__ota_start) + 1u))(len, crc, np, step);
}
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* v0.41 - why "Read from radio" said "no answer" on a real UV-32: the settings reply ('C') was one unbroken
   343-byte burst (ACK + 340-byte record + CRC) pushed at full UART speed into the BLE serial module. That is more than
   the 255-byte send ring (put() stalled the main loop) and far more than the module's small UART buffer / 20-byte
   notification queue, which has no flow control: it overflowed and the burst - ACK included - was lost or arrived
   garbled. V (13 bytes) and X (1 byte) fit in one notification, which is why they worked. Now every BLE reply goes out
   in 20-byte groups (one ATT notification each) with a pause after each group, and the page reads the settings in
   64-byte chunks ('C' with offset + length, CRC per chunk, retried), so no reply is longer than 67 bytes. */
#define BLE_GRP 20u                                /* bytes per BLE notification (ATT MTU 23 - 3) */
#define BLE_GAP_MS 15u                             /* pause after each group: the module sends it before the next arrives */
#define BLE_CHUNK 64u                              /* largest settings chunk the page may ask for */
static uint32_t ble_tx_n;
static void ble_drain(void)                        /* wait until the send ring is empty and the last byte has left */
{
    for (uint32_t i = 0; i < 400000u && u1q_r != u1q_w; i++) { }
    for (uint32_t i = 0; i < 200000u && !(U_ISR & 0x40u); i++) { }
}
static void bput(uint32_t c)                       /* one reply byte, paced in 20-byte groups */
{
    put(c);
    if (++ble_tx_n % BLE_GRP == 0u) { ble_drain(); delay_ms(BLE_GAP_MS); }
}
static void bput_blk(const uint8_t *p, uint32_t n) /* ACK, n bytes, CRC16 of those bytes */
{
    uint32_t crc = crc16x(p, n);
    bput(0x06); for (uint32_t r = 0; r < n; r++) bput(p[r]); bput(crc >> 8); bput(crc);
}
static void ble_frame(uint8_t *fb, uint32_t len)   /* fb: cmd addr3 len2 data crc2 */
{
    uint32_t cmd = fb[0], addr = (uint32_t)fb[1] << 16 | (uint32_t)fb[2] << 8 | fb[3], crc = (uint32_t)fb[6 + len] << 8 | fb[7 + len], r;
    ble_tx_n = 0;
    if (crc16x(fb, 6 + len) != crc) { bput(0x15); bput('C'); return; }
    ble_ok = 1; ble_frames++;                      /* a good frame: this speed is the module's */
    ble_touch();                                   /* v0.50.2: every valid frame keeps the session alive */
    if (cmd == 'V') {
        if (!ble_auth) { ble_auth = 1; ble_redraw = 1; }
        bput(0x06); bput('U'); bput('B'); bput(UB_VER_MAJ); bput(UB_VER_MIN);
        bput(GX.any); bput(GX.head_sect); bput(GX.head_idx); bput(GX.head_idx >> 8);
        for (uint32_t k = 0; k < 4u; k++) bput(GX.sect_seq >> (8u * k));
    } else if (ble_auth != 2u) {
        if (!ble_auth) { ble_auth = 1; ble_redraw = 1; }
        bput(0x15); bput('P');
    } else if (cmd == 'Q' && len == 0u) { bput(0x06);
    } else if (cmd == 'R') {                       /* GPX download: same read-only window as the cable */
        uint32_t n = len == 2u ? ((uint32_t)fb[6] << 8 | fb[7]) : 0u;
        if (n - 1u < 256u && addr >= UB_FLASH_MIN && addr + n <= UB_FLASH_END) { fl_read(0, addr, fb + 8, n); bput_blk(fb + 8, n); }
        else { bput(0x15); bput('A'); }
    } else if (cmd == 'C') {                       /* settings record (config v3, 340 bytes): chunk = offset (addr) + length */
        uint8_t *s = fb + 8;                       /* v0.42: settings (340) followed by the extras (32) = 372 bytes */
        uint32_t n = len == 2u ? ((uint32_t)fb[6] << 8 | fb[7]) : (len == 0u ? (uint32_t)sizeof S : 0u);
        if (len == 0u) addr = 0;                   /* old pages: whole record, still paced */
        if (n >= 1u && (len == 0u || n <= BLE_CHUNK) && addr + n <= sizeof S + sizeof E) {
            for (r = 0; r < n; r++) s[r] = addr + r < sizeof S ? ((const uint8_t *)&S)[addr + r] : ((const uint8_t *)&E)[addr + r - sizeof S];
            bput_blk(s, n); }
        else { bput(0x15); bput('A'); }
    } else if (cmd == 'W') {                       /* one field, validated by the core (ub_ble_set) */
        if (len >= 1u && (fb[6] == UB_BS_TARGET || fb[6] == UB_BS_PKTF) && ub_ext_set(&E, fb[6], fb + 7, len - 1u)) { ext_dirty = 1; ble_redraw = 1; bput(0x06); }
        else if (len >= 1u && ub_ble_set(&S, fb[6], fb + 7, len - 1u)) {
            settings_dirty = 1; pal_set(theme_now()); if (fb[6] == UB_BS_BRIGHT && !bl_dark) bl_on(); ble_redraw = 1; bput(0x06); }
        else { bput(0x15); bput('V'); }
    } else if (cmd == 'S') { ext_dirty = 1; if (save_settings()) bput(0x06); else { bput(0x15); bput('V'); } }
    else if (cmd == 'E' && len == 0u) { rt_clear(); bput(0x06); }          /* v0.42: erase the GPX route (6 sectors) */
    else if (cmd == 'I' && len == 0u) { boot_img_clear(); bput(0x06); }    /* v0.50: erase custom boot image (33 sectors) */
    else if (cmd == 'B') {                                                 /* v0.50: boot image chunk at offset addr */
        if (ub_boot_write_ok(addr, len) && ub_fl_write(&FL, UB_BOOT_BASE + addr, fb + 6, len)) bput(0x06);
        else { bput(0x15); bput('A'); }
    }
    else if (cmd == 'P') {                         /* v0.42: route chunk at offset addr (inside the route region, one page) */
        if (ub_rt_write_ok(addr, len) && ub_fl_write(&FL, UB_RT_BASE + addr, fb + 6, len)) { bput(0x06); if (addr == 0u) ble_redraw = 1; }
        else { bput(0x15); bput('A'); }
    }
    else if (cmd == 'T') {                         /* v0.41 time (+ position) from the computer: fallback only, live GPS wins */
        int32_t la = 0, lo = 0; uint8_t ps = 0;
        uint32_t res = ub_sync_apply(&CLK, fb + 6, len, up_s, (int)(gps_on && g_fix), &la, &lo, &ps);
        if (res & UB_SY_BAD) { bput(0x15); bput('V'); }
        else {
            if (ps) { ST.last_lat = la; ST.last_lon = lo; ST.last_set = 1; pos_ble = 1; st_dirty = 1; }
            ble_redraw = 1; bput(0x06); bput(res); bput(CLK.src);
        }
    }
    else if (cmd == 'X' && len >= 1u) {            /* remote control */
        if (fb[6] == 1u) { bput(0x06); do_beacon(1); ble_redraw = 1; }
        else if (fb[6] == 2u) { bput(0x06); if (settings_dirty) save_settings(); ble_drain(); delay_ms(50); restart(); }
        else if (fb[6] == 3u && len == 2u && fb[7] < 20u) { bput(0x06); on_key(fb[7]); }
        else { bput(0x15); bput('X'); }
    } else if (cmd == 'U' && len == 8u) {          /* firmware update over Bluetooth */
        uint32_t fl = le32(fb + 6), fc = le32(fb + 10), e = (uint32_t)ub_ota_check(fl, batt ? batt_dv() : 0u);
        if (e || txing) { bput(0x15); bput(e == UB_OTA_BATT ? 'B' : 'L'); }
        else { ota_prep(); bput(0x06); ota_start(fl, fc); }
    } else if (cmd == 'Q') bput(0x06);
    else { bput(0x15); bput('F'); }
    (void)r;
}
static void ble_poll(void)
{
    uint8_t *fb = (uint8_t *)0x20003400u;          /* frame buffer (spare RAM, as the cable link) */
    if (!ble_link()) ble_t = up_s;                 /* v0.50.2: PA14 low no longer clears ble_auth */
    else if (!ble_ok && up_s - ble_t >= 3u) {      /* linked, nothing good yet: next speed (WaveX's hunt) */
        ble_bi = (ble_bi + 1u) % 10u; ble_t = up_s; u1_speed(ble_brr()); ble_n = 0;
    }
    if (ble_n && up_s - ble_rx_t > 1u) ble_n = 0;  /* stale half frame */
    while (bq_r != bq_w) {
        uint32_t b = bq[bq_r & 127u]; bq_r++; ble_rx_t = up_s;
        if (ble_n == 0u) { if (b == 0x5Au) ble_n = 1; continue; }
        if (ble_n == 1u) { ble_n = b == 0xA5u ? 2u : b == 0x5Au ? 1u : 0u; continue; }
        fb[ble_n - 2u] = (uint8_t)b; ble_n++;
        if (ble_n == 8u) { uint32_t l = (uint32_t)fb[4] << 8 | fb[5]; if (l > 256u) { ble_n = 0; continue; } ble_need = 10u + l; }
        if (ble_n >= 8u && ble_n == ble_need) { ble_n = 0; ble_frame(fb, ble_need - 10u); }
    }
    if (ble_auth && ble_idle30()) { ble_redraw = ble_auth == 1u ? 2u : 1u; ble_auth = 0; }   /* 30 s without a valid frame */
    { uint32_t a = ble_active(); if (a != ble_shown) { ble_shown = a; if (!ble_redraw) ble_redraw = 1; } }
}
static void ble_step(void)
{
    if (!ble_on) return;
    ble_poll();
    if (!ble_redraw) return;
    { uint32_t r = ble_redraw; ble_redraw = 0;
      if (ble_auth == 1u) { if (bl_dark) { bl_dark = 0; bl_on(); } redraw(1); }
      else if (r == 2u || scr <= SC_PARK || scr == SC_MAP || scr == SC_FM || scr == SC_MENU) redraw(1); }
}

/* ---------------- keys ---------------- */
static void draw_ble_auth(void)
{
    lcd_clear(); top_bar("BLUETOOTH");
    lclr(); lput(0, L_BLE_ASK); row(&F_SML, 90, C_ACCENT);
    lclr(); lput(0, L_BLE_HINT); row(&F_SML, 130, C_TEXT);
}
static void redraw(int full)
{
    pal_set(theme_now());
    if (ble_auth == 1u) { if (full) draw_ble_auth(); if (k_sos_cd) draw_sos_cd(k_sos_cd); return; }
    if (scr == SC_TRACK) draw_track(full); else if (scr == SC_SPEEDO) draw_speedo(full); else if (scr == SC_PARK) draw_park(full);
    else if (scr == SC_MAP) draw_map(full); else if (scr == SC_MENU) draw_menu(full); else if (scr == SC_EDIT) draw_edit(); else if (scr == SC_STATS) draw_stats();
    else if (scr == SC_HIST) draw_hist(); else if (scr == SC_CONFIRM) draw_confirm(); else if (scr == SC_SUB) draw_sub(full);
    else if (scr == SC_ABOUT) draw_about(); else if (scr == SC_KEYS) draw_keys(); else if (scr == SC_FM) draw_fm(full);
    /* Countdown overlay is always last: the normal 1 Hz redraw must not cover it. */
    if (k_sos_cd) draw_sos_cd(k_sos_cd);
}
static uint32_t main_scr = SC_TRACK;
static void trip_reset_now(void)                /* odometer day counter: only the current trip, totals untouched */
{
    ub_trip_day_reset(&ST.T, utc_now());
    save_stats(); note(L_TEXT("Trip reset (ODO kept)", "Trip gel\201scht (ODO ok)"));
}
static void leave_stats(void) { stats_arm = 0; scr = stats_back; if (scr == SC_MENU) draw_menu(1); else redraw(1); }
static void next_scr(int32_t d)                  /* main screen cycle Tracker > Speedo > Back to Car > Map > FM (v0.44) */
{
    static const uint8_t cyc[5] = { SC_TRACK, SC_SPEEDO, SC_PARK, SC_MAP, SC_FM };
    uint32_t i = 0;
    while (i < 4u && cyc[i] != scr) i++;
    if (scr == SC_FM) { fm_en = fm_pm = 0; fm_save(); }
    main_scr = scr = cyc[(i + (d > 0 ? 1u : 4u)) % 5u];
    if (scr == SC_MAP) map_enter();
    redraw(1);
}
static void on_key(uint32_t k)
{
    if (ble_auth == 1u) {
        if (k == K_OK) { ble_auth = 2u; ble_touch(); note(L_BLE_OK); redraw(1); }
        else if (k == K_BACK) { ble_auth = 0u; ble_set(0); note(L_BLE_DENY); redraw(1); }
        return;
    }
    if (scr == SC_EDIT) { edit_key(k); return; }
    if (scr == SC_CONFIRM) {
        if (k == K_OK) {
            if (confirm_item == MI_SAVETRIP) { save_trip(); note(L_TEXT("Trip saved", "Trip gespeichert")); }
            else if (confirm_item == MI_ERGPX) { ub_gpx_clear(&FL, &GX); note(L_TEXT("Track erased", "Track gel\201scht")); }
            else if (confirm_item == MI_RTCLR) { rt_clear(); note(L_RT_CLEARED); }
            else if (confirm_item == MI_SOS_CONF) { do_sos(); }
            else if (confirm_item == MI_RESET) {
                set_defaults(); save_settings(); memset(&ST, 0, sizeof ST); ub_trip_reset(&ST.T.trip, utc_now()); save_stats();
                ub_gpx_clear(&FL, &GX); note(L_TEXT("Factory reset done", "Werksreset fertig")); pal_set(theme_now());
            }
        }
        scr = SC_MENU; draw_menu(1); return;
    }
    if (scr == SC_ABOUT) { if (k == K_BACK || k == K_OK) { scr = SC_MENU; draw_menu(1); } return; }
    if (scr == SC_KEYS) {
        if (k == K_DOWN || k == K_P2 || k == K_HASH) { keys_pg_i = (keys_pg_i + 1u) % 7u; draw_keys(); }
        else if (k == K_UP || k == K_P1) { keys_pg_i = (keys_pg_i + 6u) % 7u; draw_keys(); }
        else if (k == K_BACK || k == K_OK) { scr = SC_MENU; draw_menu(1); }
        return;
    }
    if (scr == SC_STATS) {
        uint32_t zero = k < 20u && digit_of[k] == 0u;
        if (k == K_BACK) { if (stats_arm) { stats_arm = 0; draw_stats(); } else leave_stats(); }
        else if (zero || k == K_OK) { if (stats_arm) { stats_arm = 0; trip_reset_now(); } else stats_arm = 1; draw_stats(); }
        return;
    }
    if (scr == SC_HIST) {
        if (k == K_DOWN && hist_i + 1u < hist_n) { hist_i++; draw_hist(); }
        else if (k == K_UP && hist_i) { hist_i--; draw_hist(); }
        else if (k == K_BACK) { scr = SC_MENU; draw_menu(1); }
        return;
    }
    if (scr == SC_SUB) {
        uint32_t is_fq = sub_item == MI_FREQ;
        uint32_t n = is_fq ? (freq_st ? ub_reg_nfreq(freq_pick_r) : UB_NREG) : opt_count(sub_item);
        if (k == K_UP || k == K_P1) { sub_i = sub_i ? sub_i - 1u : n - 1u; draw_sub(0); }
        else if (k == K_DOWN || k == K_P2) { sub_i = sub_i + 1u < n ? sub_i + 1u : 0u; draw_sub(0); }
        else if (k == K_OK) {
            if (is_fq && !freq_st) {
                freq_pick_r = (uint8_t)sub_i; freq_st = 1;
                sub_i = ub_reg_find_freq(freq_pick_r, cur_freq(), ub_reg_is_custom(S.region, S.freq_r));
                sub_top = 0; draw_sub(1);
            } else if (is_fq && ub_reg_is_custom(freq_pick_r, sub_i)) {
                char b[16]; ub_utoa(S.custom_f / 100u, b, 1); ed_ret_sub = 1; edit_open(MI_CFREQ_ED, b, 6, 1);
            } else if (is_fq) {
                uint8_t b = (uint8_t)sub_i; S.region = freq_pick_r; ub_ble_set(&S, UB_BS_FREQR, &b, 1u); settings_dirty = 1;
                scr = SC_MENU; draw_menu(1);
            } else { opt_set(sub_item, sub_i); scr = SC_MENU; draw_menu(1); }
        } else if (k == K_BACK) {
            if (is_fq && freq_st) { freq_st = 0; sub_i = freq_pick_r; sub_top = 0; draw_sub(1); }
            else { scr = SC_MENU; draw_menu(1); }
        }
        return;
    }
    if (scr == SC_MENU && !mlev) {
        uint32_t d = k < 20u ? digit_of[k] : 0xFFu;
        if (d == 1u) { do_status(); draw_menu(1); }
        else if (d == 2u) { do_object(); draw_menu(1); }
        else if (d == 3u) { confirm_item = MI_SOS_CONF; scr = SC_CONFIRM; draw_confirm(); }
        else if (k == K_UP) { mcat = (mcat + 5u) % 6u; draw_menu(0); }
        else if (k == K_DOWN) { mcat = (mcat + 1u) % 6u; draw_menu(0); }
        else if (k == K_OK) { uint32_t ce; mlev = 1; cat_rng(mcat, &mi, &ce); mi_top = mi; draw_menu(1); }
        else if (k == K_BACK) { if (settings_dirty) save_settings(); scr = main_scr; redraw(1); }
        return;
    }
    if (scr == SC_MENU) {
        if (k == K_UP) { mnav_step(-1); draw_menu(0); }
        else if (k == K_DOWN) { mnav_step(1); draw_menu(0); }
        else if (k == K_P1) mi_change(mnav[mi], -1);
        else if (k == K_P2) mi_change(mnav[mi], 1);
        else if (k == K_OK) mi_ok(mnav[mi]);
        else if (k == K_BACK) { if (settings_dirty) save_settings(); mlev = 0; draw_menu(1); }
        return;
    }
    /* main screens */
    if (S.keylock) { note(L_LOCKED_HOLD); footer(); return; }
    { uint32_t arm = park_arm; park_arm = 0;   /* v0.46: DOWN twice on Back to Car (goal Car) clears the parking spot */
      if (k == K_DOWN && scr == SC_PARK && !park_home && ST.park_set) {
          if (arm) { ST.park_set = 0; ST.park_lat = ST.park_lon = 0; save_stats(); note(L_TEXT("Car spot cleared", "Parkplatz gel\201scht")); redraw(1); }
          else { park_arm = 1; note(L_TEXT("DOWN again: clear Car", "Nochmal AB: l\201schen")); footer(); }
          return; } }
    if (k == K_HASH) next_scr(1);
    else if (scr == SC_MAP && map_key(k)) { }
    else if (scr == SC_FM && fm_key(k)) { }
    else if (k == K_STAR) { S.theme = (uint8_t)((S.theme + 1u) & 3u); settings_dirty = 1; pal_set(theme_now()); if (!bl_dark) bl_on(); note(theme_nm[S.theme]); redraw(1); save_settings(); }
    else if (k == K_OK) { scr = SC_MENU; mlev = 0; draw_menu(1); }
    else if (k == K_P1) { S.prof = (uint8_t)((S.prof + 1u) & 3u); save_settings(); note(P.name); redraw(0); }
    else if (k == K_P2 && scr == SC_PARK) {
        if (g_fix) { ST.park_lat = g_lati; ST.park_lon = g_loni; ST.park_set = 1; park_home = 0; save_stats(); note(L_TEXT("Parking saved", "Parkplatz gespeichert")); } else note(L_TEXT("No GPS fix", "Kein GPS-Fix"));
        redraw(1);
    }
    else if (k == K_P2) { stats_arm = 0; stats_back = scr; scr = SC_STATS; draw_stats(); }
    else if (k < 20u && digit_of[k] == 0u && scr == SC_PARK) { park_home = (park_home + 1u) % 3u; redraw(1); }   /* Car > Zone 1 > Target */
    else if (k == K_BACK) { bl_dark = 1; bl_off(); }
}

/* v0.44 top knob: turns like # (clockwise = next), UP/DOWN in lists; ignored with locked keys, a dark screen only wakes */
static void knob_act(int32_t t)
{
    if (S.knob_off || S.keylock) return;
    bl_idle_s = 0;
    if (bl_dark) { bl_dark = 0; bl_on(); redraw(1); return; }
    if (scr <= SC_PARK || scr == SC_MAP || scr == SC_FM) next_scr(t);
    else if (scr == SC_MENU || scr == SC_SUB || scr == SC_KEYS || scr == SC_HIST) on_key(t > 0 ? K_DOWN : K_UP);
}

/* ---------------- once a second ---------------- */
static int32_t alt_f16;                          /* v0.45: altitude filter state (UB_ALT_START at boot) */
static void second_tick(void)
{
    { uint32_t gt = gps_on ? gps_utc() : 0u; if (gt) ub_clk_gps(&CLK, gt, up_s, (int)(g_fix || g_valid)); }   /* GPS time first */
    uint32_t now_utc = utc_now();
    if (msg_t) msg_t--;
    kmh10 = g_valid ? (g_kn10 * 1852u + 500u) / 1000u : 0;
    { const char *p = g_alt; int neg = 0; int32_t v = 0; if (*p == '-') { neg = 1; p++; } alt_ok = g_fix && *p >= '0' && *p <= '9'; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0'); alt_m = neg ? -v : v;
      if (alt_ok) alt_m = ub_alt_geoid(alt_m, g_lati, g_loni, S.geoid_mode, S.geoid_off, (int)g_geoid_ok); }
    ub_speedo_tick(&SPD, spd_disp(kmh10), (int)S.imperial);
    if (gps_on) {
        uint32_t add = ub_trip_update(&ST.T.trip, g_lati, g_loni, (int)(g_fix && g_valid), kmh10, (int)alt_ok, alt_ok ? ub_alt_smooth(&alt_f16, alt_m) : 0);   /* v0.45: smoothed height */
        if (add) { ST.T.odo_m += add; st_dirty = 1; }
        if (g_fix) { ST.last_lat = g_lati; ST.last_lon = g_loni; ST.last_set = 1; pos_ble = 0; }   /* live fix replaces a BLE position */
    }
    if (alt_ok && g_fix && !(up_s % 20u)) ub_prof_add(&PR, alt_m);   /* v0.42 altitude profile */
    /* Auto-Sun */
    if (now_utc && ST.last_set) { uint32_t d = (uint32_t)ub_is_day(now_utc, ST.last_lat, ST.last_lon, (int)is_day);
        if (d != is_day) { is_day = d; if (!S.theme) redraw(1); } }
    /* GPX logger */
    if (S.gpx_on && g_fix && g_valid && now_utc && kmh10 >= 20u) {
        uint32_t d = last_log_t ? ub_dist_m(last_log_lat, last_log_lon, g_lati, g_loni) : 9999u;
        uint32_t dc = (g_course + 360u - last_log_cse) % 360u; if (dc > 180u) dc = 360u - dc;
        if (d >= 25u || (dc >= 30u && up_s - last_log_t >= 5u && d >= 8u)) {
            UbPoint pt = { now_utc, g_lati, g_loni, (int16_t)alt_m, (uint8_t)(kmh10 / 10u > 255u ? 255u : kmh10 / 10u), 0 };
            ub_gpx_add(&FL, &GX, &pt);
            last_log_lat = g_lati; last_log_lon = g_loni; last_log_t = up_s; last_log_cse = g_course;
        }
    }
    /* stationary detection + GPS duty cycle (PB0) */
    /* Eco-Sleep wakeup bugfix: count 20 s check window from GPS fix acquisition (not gps_start) + wake on >=40 m movement */
    { static uint32_t prev_fix;
      if (g_fix && !prev_fix) { gps_fix_t = up_s; if (!eco_have) { eco_lat = g_lati; eco_lon = g_loni; eco_have = 1; } }
      prev_fix = g_fix;
      if (g_fix && eco_have && ub_dist_m(eco_lat, eco_lon, g_lati, g_loni) >= 40u) {
          still_s = 0; eco_lat = g_lati; eco_lon = g_loni;
      } }
    still_s = kmh10 >= 50u ? 0 : still_s + 1u;
    if (!ble_on) {
        uint32_t quiet = in_quiet(), cycle = quiet || (S.eco && still_s > 300u);
        if (gps_on && cycle && g_fix && up_s - gps_fix_t >= 20u && still_s > 10u) {
            eco_lat = g_lati; eco_lon = g_loni; eco_have = 1;
            gps_stop(); gps_off_until = up_s + (quiet ? 120u : 60u);
        } else if (!gps_on && (up_s >= gps_off_until || !cycle)) { gps_start(); gps_cycle_t = up_s; gps_fix_t = up_s; }
        if (gps_on && cycle && !g_fix && up_s - gps_cycle_t >= 120u) { gps_stop(); gps_off_until = up_s + 60u; }
    }
    /* Smart Beaconing / Fixed-Interval + Privacy-Zone Boundary Beacon (with hysteresis) + GPS Timeslot */
    if (g_fix && g_valid && !txing && ub_call_valid(S.call) && !(batt && batt_dv() < S.lowbatt_dv)) {
        UbZone z[UB_NZONES];
        ub_cfg_zones(&S, z);
        uint32_t qnow = (uint32_t)ub_in_zone_hyst(z, UB_NZONES, g_lati, g_loni, (int)was_in_zone);
        if (was_in_zone && !qnow && S.zone_bcn && BS.have) zone_bcn_pend = 1;
        if (qnow) zone_bcn_pend = 0;
        was_in_zone = qnow;
        if (!qnow && S.auto_beacon && (!bcn_retry_t || up_s >= bcn_retry_t) && ub_timeslot_ok(now_utc, S.timeslot)) {
            uint32_t want = 0;
            if (zone_bcn_pend && BS.have && up_s - BS.last_t >= ub_min_iv_s[P_MINIV]) want = 1;
            else if (S.bcn_mode == 1u) {
                uint32_t iv = ub_fixed_s[S.fixed_iv_i % UB_NFIXED];
                if (!BS.have || up_s - BS.last_t >= iv) want = 1;
            } else {
                UbBeaconCfg c = { radius_m[P.radius_i % 6u], ub_min_iv_s[P_MINIV], UB_STAND_S(P_STAND), P_CDEG, P_CKMH, P_CMINS };
                auto_reason = (uint32_t)ub_beacon_decide(&c, &BS, up_s, g_lati, g_loni, kmh10 / 10u, g_course, z, UB_NZONES);
                if (ub_auto_gate(S.auto_beacon, auto_reason)) want = 1;
            }
            if (want && !do_beacon(0)) bcn_retry_t = up_s + 5u + (tick_seed_ & 3u);
        }
    }
    man_tx_step();
    telem_step();
    if (st_dirty && up_s - st_last_save >= 300u) save_stats();
    if (!bl_dark) {
        bl_idle_s++;
        if (disp_s[S.disp_i % 5u] && bl_idle_s >= disp_s[S.disp_i % 5u]) { bl_dark = 1; bl_off(); }
        else if (!bl_dimmed && dim_s[S.dim_s_i % 5u] && bl_idle_s >= dim_s[S.dim_s_i % 5u]) bl_dim();
    }
    if (fm_run && batt && batt_dv() < S.lowbatt_dv) { fm_off(); note(L_TEXT("LOW BATT: FM off", "AKKU SCHWACH: UKW aus")); if (scr == SC_FM) redraw(0); }
    if (!bl_dark && (scr == SC_TRACK || scr == SC_SPEEDO || scr == SC_PARK || scr == SC_MAP || (scr == SC_FM && !fm_seek_d))) redraw(0);
}

static void boot_cal(void)                     /* WaveX chx_init: the radio's power table, mic and crystal trim (read only) */
{
    uint8_t b[0xC0], c[7];
    uint32_t w = xf_wake();
    xf_read(0xF000u, b, 0xC0);
    cal_ok = 1;
    for (uint32_t k = 0; k < 32u; k++) {
        uint32_t hv = b[k], mv = b[0x40u + k], lv = b[0x80u + k];
        if ((k < 13u || k >= 16u) && (hv > 0xFEu || lv < 0x20u || mv > hv || lv > mv)) cal_ok = 0;
    }
    xf_read(0xF210u, c, 7);
    if (xf_dead) cal_ok = 0; else if (c[6] <= 16u) xt_x = (uint8_t)(c[6] ^ 8u);
    cal_mic = cal_ok && c[0] >= 4u && c[0] < 0x40u ? c[0] : 0;
    if (w) hw_release();
}

static void draw_sos_cd(uint32_t secs)
{
    char b[16];
    if (bl_dark) return;
    rect(SX, SY + 22, SW, 26, C_RED);
    rect(SX + 1, SY + 23, SW - 2, 24, C_BG);
    rect(SX + 2, SY + 24, SW - 4, 22, C_RED);
    memcpy(b, "SOS in 2...", 12);
    b[7] = (char)('0' + secs);
    stxt(&F_S8, SX + (SW - 11 * 8) / 2, SY + 27, b, theme_now() == 2u ? C_BG : C_TEXT, C_RED);
}
static void key_step(uint32_t k)
{
    if (k == k_last) { if (k_stable < 255u) k_stable++; }
    else {
        if (k_last == K_STAR && !k_held && !k_swallow && k_stable >= 2u && scr <= SC_PARK && !bl_dark) on_key(K_STAR);
        if (k_last == K_SIDE1) {
            uint32_t el_ms = ck_ok ? (ck_t - k_sos_t0) / 2u : k_stable * 16u;
            if (k_sos_cd) { k_sos_cd = 0; note(L_SOS_CANCEL); if (!bl_dark) redraw(1); }
            else if (!k_held && !k_swallow && k_stable >= 2u && k_stable < 30u && el_ms < 500u && !bl_dark && !S.keylock) side_act(S.side2_act);
        }
        k_last = k; k_stable = 0; k_held = 0; k_swallow = 0; k_sos_cd = 0;
        if (k == K_SIDE1) k_sos_t0 = ck_t;
    }
    if (k == K_NONE || k == K_MULTI) return;
    if (k_stable == 2u) {
        bl_idle_s = 0;
        if (S.eco_key_rst) still_s = 0;
        if (fm_seek_d) { fm_seek_d = 0; fm_set(0); note(L_SEEK_STOP); k_swallow = 1; if (scr == SC_FM && !bl_dark) redraw(0); return; }
        if (bl_dark) { bl_dark = 0; bl_on(); redraw(1); k_swallow = 1; return; }
        if (bl_dimmed) { bl_on(); }
        if (k == K_SIDE0) { if (!S.keylock) side_act(S.side1_act); return; }
        if (k == K_SIDE1) { k_held = 0; return; }
        if (k != K_STAR || scr > SC_PARK) on_key(k);
    }
    if (k == K_SIDE1 && !k_held && k_stable >= 2u) {                    /* hold S2 (3 s): Emergency SOS (also when locked / dark) */
        uint32_t el_ms = ck_ok ? (ck_t - k_sos_t0) / 2u : k_stable * 16u;
        if (el_ms >= 3000u) {
            k_held = 1; k_sos_cd = 0; if (!do_sos() && !bl_dark) redraw(1);
        } else if (el_ms >= 1000u) {
            uint32_t cd = el_ms < 2000u ? 2u : 1u;
            if (cd != k_sos_cd) { k_sos_cd = cd; draw_sos_cd(cd); }
        }
    }
    if (k == K_STAR && scr <= SC_PARK && k_stable == 45u && !k_held && !k_swallow) {  /* hold * : key lock */
        k_held = 1; S.keylock ^= 1u; save_settings(); note(S.keylock ? L_KEYS_LOCKED : L_KEYS_UNLOCK); footer();
    }
    if ((k == K_UP || k == K_DOWN) && (scr == SC_MENU || scr == SC_SUB || scr == SC_FM) && k_stable >= 30u && !(k_stable & 3u) && !k_swallow) on_key(k);
}
void main_c(void)
{
    uint32_t tick = 0, ptt_low = 0, ptt = 0;
    k_last = K_NONE; last_s = 0;
    SYST_CSR = 0; SYST_RVR = 96000u - 1u; SYST_CVR = 0; SYST_CSR = 5;
    pins_init();
    ck_init();
    R32(GPIOA + BSRR) = FM_SEL; make_output(GPIOA, 13);      /* audio from the radio chip, FM chip lines idle (as WaveX) */
    R32(GPIOF + BSRR) = FM_SDA | FM_SCL; make_output(GPIOF, 4); make_output(GPIOF, 5);
    R32(GPIOC + BRR) = 1u << 5; make_output(GPIOC, 5);         /* Bluetooth module off (PC5 high = on) */
    make_input_pullup(GPIOC, 8); make_input_pullup(GPIOC, 9); knob = (R16(GPIOC + IDR) >> 8) & 3u;   /* v0.44 top knob */
    pal_set(1);
    lcd_init(); lcd_clear();
    is_day = 1;
    j_init(&JS, UB_SET_BASE, UB_SET_SECT, UB_SET_REC, 0x54455342u);
    j_init(&JT, UB_STAT_BASE, UB_STAT_SECT, UB_STAT_REC, 0x54415442u);
    j_init(&JH, UB_HIST_BASE, UB_HIST_SECT, UB_HIST_REC, 0x54534948u);
    { int cl = ub_cfg_load(&FL, &JS, &S); if (cl == 1) say("settings migrated v1 -> v2"); }   /* config v2; v1 records migrate */
    if (!ub_j_load(&FL, &JT, &ST, sizeof ST)) { memset(&ST, 0, sizeof ST); }
    ub_j_load(&FL, &JH, 0, sizeof(Hist));
    ub_gpx_scan(&FL, &GX);
    j_init(&JE, UB_EXT_BASE, UB_EXT_SECT, UB_EXT_REC, 0x52545842u);   /* v0.42 extras "BXTR" */
    if (!ub_j_load(&FL, &JE, &E, sizeof E)) ub_ext_defaults(&E);
    pal_set(theme_now());
    show_boot_screen();
    bl_on();
    batt_init(); batt_read();
    boot_cal();
    rf_start(); rf_sleep();
    R32(0x20001004u) = (uint32_t)u1_drain_isr;
    R32(0x40013800u) &= ~0x20u;
    NVIC_ICER = 1u << 27; NVIC_ICPR = 1u << 27;
    cable_brr = R32(0x4001380Cu);
    if (cable_brr < 100u || cable_brr > 5000u) cable_brr = 833u;
    gps_start(); gps_cycle_t = 0;
    if (!ST.T.trip.start_utc && !ST.T.trip.active_s) ub_trip_reset(&ST.T.trip, 0);
    delay_ms(800);
    alt_f16 = UB_ALT_START;
    mi = 1; stats_back = SC_MENU; rose_key = 0xFFFFFFFFu;   /* RAM starts zeroed: no initialised data */
    scr = SC_TRACK; redraw(1);
    for (;;) {
        delay_ms(2); tick++; tick_seed_++;
        ck_poll();
        knob_poll();
        if (knob_turned) { int32_t t = knob_turned; knob_turned = 0; knob_act(t); }
        if (fm_seek_d) fm_seek_poll();
        if (gps_on) gps_poll();
        ble_step();
        if (lk_ff >= 24u && scr <= SC_PARK && !txing) { lk_ff = 0; lk_run(); redraw(1); }
        if (ck_ok ? ck_t - last_s >= 2000u : (tick & 511u) == 0) {
            last_s = ck_ok ? last_s + 2000u : 0; up_s++;
            if (!ck_ok) last_s = 0;
            if ((up_s & 3u) == 0) batt_read();
            second_tick();
        }
        if ((tick & 7u) != 0) continue;            /* keys every 16 ms */
        ptt_low = (R16(GPIOA + IDR) & (1u << 10)) ? 0 : ptt_low + 1u;   /* talk button shares the cable line: 48 ms low */
        { uint32_t p = ptt_low >= 3u;
          if (p && !ptt) { bl_idle_s = 0; if (bl_dark) { bl_dark = 0; bl_on(); } if (!do_beacon(1)) redraw(0); }
          ptt = p; }
        key_step(scan());
    }
}
