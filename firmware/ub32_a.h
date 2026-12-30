/* UV-Beacon32 - APRS-only tracker firmware for the Baofeng UV-32.
 * Copyright (C) 2026 Alexander Hafner, DC7LR. GPL-3.0-or-later.
 * Built on WaveX (GPL-3.0, https://wavexradio.com): the low-level drivers in wx_hw.h are derived from WaveX 9.0
 * and adapted for UV-Beacon32 (see firmware/wx_hw.h for a summary of modifications),
 * and the radio-chip set-up below follows WaveX's rf_start / rf_tune / tx_start / tx_stop / ap_send. Thank you, WaveX. */
#include "wx_hw.h"
#include "core/ub_core.h"
#include "ub_lang.h"
static uint32_t tick_seed_, gps_on;
#define FM_SDA (1u << 4)
#define FM_SCL (1u << 5)
#define FM_SEL (1u << 13)

#define UB_VER "0.52.3"
#define UB_VER_MAJ 0u
#define UB_VER_MIN 52u   /* cable/BLE V reply carries major.minor only (0.52); the patch digit is display-only */
/* ---------------- libc bits the compiler may call ---------------- */
void *memcpy(void *d, const void *s, unsigned n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
void *memmove(void *d, const void *s, unsigned n) { uint8_t *a = d; const uint8_t *b = s; if (a < b) while (n--) *a++ = *b++; else while (n--) a[n] = b[n]; return d; }

void __aeabi_memcpy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, unsigned n) { memmove(d, s, n); }
void __aeabi_memset(void *d, unsigned n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, unsigned n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, unsigned n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, unsigned n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, unsigned n) { memset(d, 0, n); }
/* ---------------- keys (WaveX numbering) ---------------- */
#define K_BACK 0u
#define K_OK 1u
#define K_HASH 7u
#define K_STAR 15u
#define K_UP 16u
#define K_DOWN 17u
#define K_P2 18u
#define K_P1 19u
static const uint8_t digit_of[20] = { 0xFF,0xFF,0xFF,0xFF, 3,6,9,0xFF, 2,5,8,0, 1,4,7,0xFF, 0xFF,0xFF,0xFF,0xFF };
static const char t_taps[10][8] = { " 0", "-/.1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };

/* ---------------- settings ---------------- */
typedef UbProfile Profile;    /* settings types live in core/ub_core.h (config version 2, migrates v1) */
typedef UbCfgZone Zone;
typedef UbSettings Settings;
static Settings S;
static const uint16_t radius_m[6] = { 50, 100, 200, 300, 500, 1000 };
static const uint16_t zone_m[5] = { 0, 250, 500, 1000, 2000 };
/* v0.52: ub_min_iv_s[4] = {30,60,120,180} in ub_core.h */
#define stand_min ub_stand_min
static const uint16_t txd_ms[3] = { 150, 300, 500 };
static const uint8_t disp_s[5] = { 15, 30, 60, 120, 0 };
static const uint8_t dim_s[5] = { 0, 15, 30, 60, 120 };
/* v0.52: IARU region frequency tables in ub_core.h / ub32.c */
static const char *const pow_nm[5] = { "0.1W", "0.4W", "1.6W", "6.4W", "Max" };
static const char *const path_nm[4] = { "WIDE1,WIDE2", "WIDE1-1", "WIDE2-1", L_TEXT("Direct", "Direkt") };
static const char *const theme_nm[4] = { L_TH_AUTO, L_TH_DARK, L_TH_RED, L_TH_SUN };
#define sym_tab ub_sym_tab
#define sym_nm ub_sym_nm
#define sym_index ub_sym_index
static void set_defaults(void) { ub_cfg_defaults(&S); }
#define P (S.p[S.prof & 3u])

/* ---------------- statistics ---------------- */
typedef struct { UbTotals T; int32_t park_lat, park_lon, last_lat, last_lon; uint8_t park_set, last_set, pad[2]; } Stats;
typedef struct { uint32_t start, dist, moving, active, beacons; uint16_t maxs, avgs; int16_t amin, amax; uint16_t gain, loss; uint8_t pad[12]; } Hist;   /* 48 */
static Stats ST;
static uint32_t st_dirty, st_last_save;

/* ---------------- flash glue (memory chip woken only for each access, as WaveX does) ---------------- */
static void fl_read(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void)c; uint32_t w = xf_wake(); xf_read(a, d, n); if (w) hw_release(); }
static int fl_erase(void *c, uint32_t a)
{
    (void)c; uint32_t w, ok;
    if (a < UB_FLASH_MIN || a >= UB_FLASH_END) return 0;     /* belt and braces: the core checks too */
    w = xf_wake(); xf_wren();
    xf_cs(1); xf_byte(0x20); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a); xf_cs(0);
    ok = xf_wait(600); if (w) hw_release(); return (int)ok;
}
static int fl_prog(void *c, uint32_t a, const uint8_t *d, uint32_t n)
{
    (void)c; uint32_t w, ok;
    if (a < UB_FLASH_MIN || a + n > UB_FLASH_END) return 0;
    w = xf_wake(); xf_wren();
    xf_cs(1); xf_byte(0x02); xf_byte(a >> 16); xf_byte(a >> 8); xf_byte(a);
    while (n--) xf_byte(*d++);
    xf_cs(0); ok = xf_wait(20); if (w) hw_release(); return (int)ok;
}
static const UbFlash FL = { fl_read, fl_erase, fl_prog, 0 };
static UbJournal JS;   /* settings: "BSET" */
static UbJournal JT;   /* odometer / current trip: "BTAT" */
static UbJournal JH;   /* trip history: "HIST" */
static UbJournal JE;   /* v0.42 extras (target locator, packet format): "BXTR" at 0x1F8000 */
static UbExtra E; static uint32_t ext_dirty;
static UbProf PR;      /* v0.42 altitude profile (RAM only) */
static void j_init(UbJournal *j, uint32_t base, uint32_t sect, uint32_t rec, uint32_t magic) { memset(j, 0, sizeof *j); j->base = base; j->sectors = sect; j->rec = rec; j->magic = magic; j->ver = 1; }
static UbGpx GX;

/* ---------------- state ---------------- */
enum { SC_TRACK, SC_SPEEDO, SC_PARK, SC_MENU, SC_EDIT, SC_STATS, SC_HIST, SC_CONFIRM, SC_SUB, SC_ABOUT, SC_MAP, SC_KEYS, SC_FM };
static uint32_t park_arm;   /* v0.46 */
static uint32_t scr, up_s, ck_t, ck_last, ck_tb, ck_ok, bl_dark, bl_dimmed, bl_idle_s, is_day, park_home, msg_t;
static uint32_t last_s, bcn_retry_t, zone_bcn_pend;
static void redraw(int full);
static char msg[24];
static uint32_t kmh10, alt_ok, gps_cycle_t, gps_off_until, still_s, cp4819, rf_band, cal_ok, cal_mic, xt_x, tx_r40, txing;
static int32_t alt_m, last_log_lat, last_log_lon;
static uint32_t last_log_t, last_log_cse, csma_busy, auto_reason, tx_count_s;
static uint32_t gps_fix_t, eco_have, was_in_zone, bcn_seq, telem_seq, rot_idx;
typedef struct { uint8_t mask, path, bits, tries; uint32_t seq, next_t, a1, a2, a3, a4, a5; } TelemQ;
static TelemQ TQ;
static uint32_t man_pend, man_until;
static int32_t eco_lat, eco_lon;
static UbSpeedoScale SPD;
static UbBeaconState BS;
static uint32_t g_time_ok;

/* ---------------- WaveX-style timekeeping: a general timer at 2000 counts a second (TIM2/3/16/17; TIM14 is the backlight) ---------------- */
static void ck_init(void)
{
    static const uint32_t tims[4][3] = { { 0x40000000u, 0x4002101Cu, 0 }, { 0x40000400u, 0x4002101Cu, 1 }, { 0x40014400u, 0x40021018u, 17 }, { 0x40014800u, 0x40021018u, 18 } };
    uint32_t a, d;
    for (uint32_t i = 0; i < 4u && !ck_ok; i++) {
        uint32_t tb = tims[i][0];
        R32(tims[i][1]) |= 1u << tims[i][2];
        R32(tb + 0x28) = 63; R32(tb + 0x2C) = 0xFFFFu; R32(tb + 0x14) = 1; R32(tb + 0x00) = 1;
        (void)SYST_CSR; while (!(SYST_CSR & 0x10000u)) ;
        a = R32(tb + 0x24);
        for (d = 0; d < 20u; d++) while (!(SYST_CSR & 0x10000u)) ;
        d = (R32(tb + 0x24) - a) & 0xFFFFu;
        R32(tb + 0x00) = 0;
        if (d < 2500u || d > 40000u) continue;
        R32(tb + 0x28) = udiv(d * 8u + 2u, 5, &a) - 1u;
        R32(tb + 0x14) = 1; R32(tb + 0x00) = 1;
        ck_tb = tb; ck_last = R32(tb + 0x24) & 0xFFFFu; ck_ok = 1;
    }
}
static void ck_poll(void)
{
    if (!ck_ok) return;
    uint32_t c = R32(ck_tb + 0x24) & 0xFFFFu;
    ck_t += (c - ck_last) & 0xFFFFu; ck_last = c;
}
static void up_s_catchup(void)
{
    ck_poll();
    while (ck_ok && ck_t - last_s >= 2000u) { last_s += 2000u; up_s++; }
}
static uint32_t gps_utc(void)        /* WaveX's utc_now (GPS sentence time), through the core's calendar */
{
    if (!g_time[0] || !g_date[0]) return 0;
    uint32_t d = (uint32_t)(g_date[0] - '0') * 10u + (uint32_t)(g_date[1] - '0'), m = (uint32_t)(g_date[3] - '0') * 10u + (uint32_t)(g_date[4] - '0');
    uint32_t y = (uint32_t)(g_date[6] - '0') * 10u + (uint32_t)(g_date[7] - '0');
    if (m < 1u || m > 12u || y < 24u) return 0;
    return ub_unix(2000u + y, m, d, (uint32_t)(g_time[0] - '0') * 10u + (uint32_t)(g_time[1] - '0'),
                   (uint32_t)(g_time[3] - '0') * 10u + (uint32_t)(g_time[4] - '0'), (uint32_t)(g_time[6] - '0') * 10u + (uint32_t)(g_time[7] - '0'));
}
/* v0.41: one clock for every time readout. GPS time feeds it (and always wins while it is live); without GPS
   (indoors, or GPS paused while Bluetooth is on) the web page's time sync (BLE 'T') sets it; it runs on the uptime tick. */
static UbClock CLK;
static uint32_t pos_ble;                       /* 1 = ST.last_lat/lon came from the web page, not from a GPS fix */
static uint32_t utc_now(void) { return ub_clk_now(&CLK, up_s); }

/* ---------------- backlight (WaveX bl_on/bl_off with TIM14 PWM) ---------------- */
#define TIM14_BASE 0x40002000u
static uint32_t theme_now(void);
static void bl_pwm(uint32_t b)
{
    if (b < 10u) b = 10u;
    if (b >= 100u) {
        R32(TIM14_BASE) = 0;
        R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 8)) | (1u << 8);
        R32(GPIOA + BSRR) = LCD_BL; return;
    }
    R32(0x4002101Cu) |= 1u << 8;
    R32(TIM14_BASE + 0x28) = 0; R32(TIM14_BASE + 0x2C) = 999; R32(TIM14_BASE + 0x18) = 0x68; R32(TIM14_BASE + 0x34) = b * 10u;
    R32(TIM14_BASE + 0x20) = 1; R32(TIM14_BASE + 0x14) = 1; R32(TIM14_BASE + 0x00) = 0x81;
    R32(GPIOA + 0x20) = (R32(GPIOA + 0x20) & ~(0xFu << 16)) | (4u << 16);
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 8)) | (2u << 8);
}
static void bl_on(void)
{
    uint32_t b = S.bright < 10u ? 10u : S.bright > 100u ? 100u : S.bright;
    if (theme_now() == 2u && b > 25u) b = 25u;   /* Night-Red: auto-dimmed backlight */
    bl_dimmed = 0;
    bl_pwm(b);
}
static void bl_dim(void) { bl_dimmed = 1; bl_pwm(15u); }
static void bl_off(void)
{
    R32(GPIOA + 0x00) = (R32(GPIOA + 0x00) & ~(3u << 8)) | (1u << 8);
    R32(GPIOA + BRR) = LCD_BL; R32(TIM14_BASE) = 0;
}

/* ---------------- themes ---------------- */
static void pal_set(uint32_t t)    /* t: 1 dark, 2 night red, 3 sunlight */
{
    static const uint16_t dark[PAL_N] = { 0x0000, 0x0000, 0x18E3, 0xFFFF, 0x8C72, 0xFE62, 0x368B, 0xF904, 0x2EB7, 0x0C3F, 0xFE62, 0x39C7, 0xFBE0, 0xBADE, 0x2965, 0x0885, 0x4A69, 0x2EB7 };
    static const uint16_t red[PAL_N] = { 0x0000, 0x0000, 0x2000, 0xF800, 0x7800, 0xF800, 0xC000, 0xF800, 0xB000, 0x9000, 0xF800, 0x3000, 0xD000, 0xA000, 0x2000, 0x1000, 0x4000, 0xF800 };
    static const uint16_t sun[PAL_N] = { 0xFFFF, 0xFFFF, 0xE71C, 0x0000, 0x4208, 0x8200, 0x0400, 0xC000, 0x0410, 0x001F, 0x8200, 0xC618, 0xC300, 0x8010, 0xEF5D, 0xDEFB, 0xBDF7, 0x0010 };
    const uint16_t *s = t == 2u ? red : t == 3u ? sun : dark;
    for (uint32_t i = 0; i < PAL_N; i++) pal[i] = s[i];
}
static uint32_t theme_now(void) { return S.theme ? S.theme : is_day ? 1u : 2u; }

/* ---------------- safe drawing (v0.2): everything stays 10 px inside the UV-32's bezel ---------------- */
#define SX UB_SAFE_X
#define SY UB_SAFE_Y
#define SW UB_SAFE_W
#define SH UB_SAFE_H
#define SR (UB_SAFE_X + UB_SAFE_W)
#define SB (UB_SAFE_Y + UB_SAFE_H)
static void rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c)
{
    if (ub_clip_safe(&x, &y, &w, &h)) lcd_rect((uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, c);
}
static void stxt(const Font *f, int32_t x, int32_t y, const char *s, uint32_t fg, uint32_t bg)   /* text clipped to the safe area */
{
    char b[32]; uint32_t n = 0;
    if (x < SX || y < SY || y + (int32_t)f->h > SB) return;
    while (s[n] && n < 31u && x + (int32_t)((n + 1u) * f->w) <= SR) { b[n] = s[n]; n++; }
    b[n] = 0;
    if (n) text(f, (uint32_t)x, (uint32_t)y, b, fg, bg);
}
static void draw_bits(int32_t x, int32_t y, const uint16_t *rows, uint32_t nr, uint32_t w, uint32_t sc, uint32_t fg, uint32_t bg)
{
    for (uint32_t r = 0; r < nr; r++) {
        uint32_t bits = rows[r];
        rect(x, y + (int32_t)(r * sc), (int32_t)(w * sc), (int32_t)sc, bg);
        for (uint32_t c = 0; c < w; c++) if (bits & (0x8000u >> c)) {
            uint32_t s0 = c; while (c + 1u < w && (bits & (0x8000u >> (c + 1u)))) c++;
            rect(x + (int32_t)(s0 * sc), y + (int32_t)(r * sc), (int32_t)((c - s0 + 1u) * sc), (int32_t)sc, fg);
        }
    }
}
/* ---------------- original CC0-1.0 APRS graphics created for UV-Beacon32 - same order as ub_sym_tab ----------------
   16x16 sprites in up to 3 colours of the original artwork (tools/mkicons.py -> ub_icons.h). Dark theme: colours lifted
   so black outlines stay visible; Day: the original colours; Night Red: every colour turned into a red of the same
   brightness (keeps night vision). Transparent pixels are left alone (map lines show through). */
#include "ub_icons.h"
#include "ub_icons_packed.h"
static uint32_t sym_col(uint32_t c)
{
    if (theme_now() == 2u) {
        uint32_t l = (77u * (((c >> 11) & 31u) << 3) + 150u * (((c >> 5) & 63u) << 2) + 29u * ((c & 31u) << 3)) >> 8;
        return ((64u + l * 3u / 4u) >> 3) << 11;
    }
    return c;
}
static void draw_sym(int32_t x, int32_t y, uint32_t i, uint32_t sc, uint32_t clr)   /* clr: background to clear first, or 0 = keep */
{
    const uint16_t *pl; uint32_t col[4];
    if (i >= UB_NSYM) i = 0;
    pl = ub_ic_pal[i] + (theme_now() == 3u ? 3u : 0u);
    for (uint32_t k = 0; k < 3u; k++) col[k + 1u] = sym_col(pl[k]);
    if (clr) rect(x, y, (int32_t)(16u * sc), (int32_t)(16u * sc), clr);
    const uint32_t *rows=ub_ic_rows+ub_ic_off[i]; uint32_t mask=ub_ic_mask[i];
    for (uint32_t r = 0; r < 16u; r++,mask>>=1) {
        if (!(mask&1u)) continue;
        uint32_t bits = *rows++;
        for (uint32_t c = 0; c < 16u; c++) {
            uint32_t v = (bits >> (30u - 2u * c)) & 3u, s0 = c;
            if (!v) continue;
            while (c + 1u < 16u && ((bits >> (28u - 2u * c)) & 3u) == v) c++;
            rect(x + (int32_t)(s0 * sc), y + (int32_t)(r * sc), (int32_t)((c - s0 + 1u) * sc), (int32_t)sc, col[v]);
        }
    }
}
/* status bar icons (1x): Bluetooth rune (v2 feature: drawn dim = off), GPS satellite */
static const uint16_t ic_bt[13] = { 0x1000,0x1800,0x1400,0x9200,0x5400,0x3800,0x1000,0x3800,0x5400,0x9200,0x1400,0x1800,0x1000 };
static const uint16_t ic_gps[13] = { 0x0000,0xE000,0xF000,0x7800,0x3B00,0x0780,0x0FC0,0x0780,0x01B8,0x003C,0x001E,0x000E,0x0000 };
/* Speedo sunrise / sunset pictograms, 14x10, same bit order as ic_bt (leftmost pixel = 0x8000):
   arrow (up = sunrise, down = sunset) left, half sun on the right, horizon line along the bottom */
static const uint16_t ic_sunrise[10] = { 0x0200,0x0700,0x0F80,0x0238,0x027C,0x027C,0x00FC,0x00FC,0x7FFC,0x0000 };
static const uint16_t ic_sunset[10]  = { 0x0200,0x0200,0x0238,0x0FBC,0x073C,0x027C,0x00FC,0x00FC,0x7FFC,0x0000 };
/* the big digit font at twice its size, for the speedometer */
static void text_x2(uint32_t x, uint32_t y, const char *s, uint32_t fg)
{
    const Font *f = &F_BIG;
    uint8_t *px = (uint8_t *)0x20002000u;     /* spare memory above the stack (as WaveX uses it) */
    uint32_t cf = cx(fg), cb = cx(C_BG);
    for (; *s; s++, x += f->w * 2u) {
        uint32_t c = (uint8_t)*s - f->first, a = 0, b = 0, i = 0, left = 0, acc = 0, nib = 0;
        if (x < SX || x + f->w * 2u > SR || y < SY || y + f->h * 2u > SB) break;   /* safe area */
        const uint8_t *p = 0;
        if (c < f->count) { a = f->lead[c]; p = f->bits + f->off[c]; b = a + *p++; }
        for (uint32_t n = 0; n < (uint32_t)f->w * f->h; n++) {
            if (!left) { acc = i >= a && i < b ? font_packed_byte(f, p, &nib) : 0u; i++; left = 4; }
            px[n] = (uint8_t)((acc >> 6) & 3u); acc <<= 2; left--;
        }
        lcd_window(x, y, f->w * 2u, f->h * 2u);
        for (uint32_t r = 0; r < f->h * 2u; r++)
            for (uint32_t k = 0; k < f->w * 2u; k++) {
                uint32_t col = px[(r >> 1) * f->w + (k >> 1)] >= 2u ? cf : cb;
                wr_byte(col >> 8); wr_byte(col & 0xFFu);
            }
        R32(GPIOC + BSRR) = LCD_CS;
    }
}

/* ---------------- radio chip: WaveX's sequences, reduced to plain wide FM without tones ---------------- */
static const struct { uint16_t mhz, r1a, r40; } bandw[11] = {
    { 740, 0x1F80, 0x3AF0 }, { 370, 0x2F50, 0x39F0 }, { 260, 0x9F30, 0x385C }, { 185, 0x3F48, 0x38F0 },
    { 124, 0xAF28, 0x375C }, { 93, 0x4F44, 0x37F0 }, { 62, 0xBF24, 0x365C }, { 47, 0x5F42, 0x36F0 },
    { 31, 0xCF22, 0x355C }, { 24, 0x6F41, 0x35F0 }, { 16, 0xDF21, 0x345C } };
static void rf_freq(uint32_t f)               /* WaveX rf_freq: crystal trim from the factory calibration */
{
    uint32_t r, xi = xt_x ^ 8u, d = xi > 8u ? xi - 8u : 8u - xi;
    if (cp4819) {
        uint32_t b = 0;
        while (b < 11u && f < bandw[b].mhz * 100000u) b++;
        if (b < 11u && b != rf_band) { rf_band = b; rf_write(0x1A, bandw[b].r1a); rf_write(0x40, bandw[b].r40); }
    }
    d = udiv(f * d, 2000000u, &r);
    f = xi > 8u ? f + d : f - d;
    rf_write(0x38, f & 0xFFFFu); rf_write(0x39, f >> 16);
}
static void rf_start(void)                    /* WaveX rf_start (chip reset + factory list, FD6818 variant) */
{
    static const uint8_t fd18[] = { 0x00,0x80,0x00, 0x00,0x00,0x00, 0x37,0x1D,0x0F, 0x13,0x03,0xBE, 0x12,0x03,0x7B, 0x11,0x02,0x7B, 0x10,0x00,0x7A,
        0x14,0x00,0x19, 0x49,0x2A,0x38, 0x7B,0x84,0x20, 0x1F,0x54,0x54, 0x25,0xC1,0xBA, 0x77,0x88,0xEF, 0x3E,0xA0,0x37, 0x19,0x10,0x41, 0x7D,0xE9,0x40,
        0x4D,0xA0,0x15, 0x4E,0x5C,0x10 };
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B | SPK | LAMP | RF_SCK | RF_SDA;
    R32(GPIOC + BSRR) = RF_SCN;
    for (uint32_t i = 0; i < 5; i++) make_output(GPIOC, i);
    R32(GPIOC + BRR) = 1u << 6;
    make_output(GPIOC, 6); make_output(GPIOC, 7);
    for (uint32_t i = 13; i < 16; i++) make_output(GPIOC, i);
    delay_ms(50);
    for (uint32_t i = 0; i < sizeof rf_init_seq; i += 3) {
        if (rf_init_seq[i] == 0xFFu) rf_write(0x40, (rf_read(0x40) & 0xF000u) | 0x050Au);
        else rf_write(rf_init_seq[i], ((uint32_t)rf_init_seq[i + 1] << 8) | rf_init_seq[i + 2]);
    }
    cp4819 = rf_read(0) == 0x4819u;
    rf_band = 0xFF;
    if (cp4819) {
        for (uint32_t i = 0; i < sizeof fd18; i += 3) rf_write(fd18[i], ((uint32_t)fd18[i + 1] << 8) | fd18[i + 2]);
        for (uint32_t i = 0; i < sizeof rf_init_seq; i += 3) if (rf_init_seq[i] == 0x09u) rf_write(0x09, ((uint32_t)rf_init_seq[i + 1] << 8) | rf_init_seq[i + 2]);
    }
    rf_write(0x47, cp4819 ? 0x6040u : 0x6042u);   /* audio off */
}
static void rf_sleep(void)                    /* the factory nap (WaveX ps_step): 0x30 = 0, 0x37 = 0x1D00 */
{
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B | SPK;
    rf_write(0x30, 0x0000); rf_write(0x37, 0x1D00);
}
static void rf_rx(uint32_t f)                 /* wake + WaveX rf_tune for plain FM, factory squelch level 3 */
{
    static const struct { uint16_t below; uint8_t corr, nz; } t[] = { { 130, 255, 0 }, { 150, 10, 1 }, { 155, 8, 1 }, { 400, 34, 0 }, { 450, 30, 2 }, { 0xFFFF, 25, 2 } };
    uint32_t r, mhz = udiv(f, 100000, &r), i = 0, op, d;
    rf_write(0x37, cp4819 ? 0x1D0Fu : 0x9D1Fu);
    delay_ms(8);
    rf_write(0x37, cp4819 ? 0x1F0Fu : 0x9F1Fu);
    rf_write(0x30, 0x0000);
    rf_freq(f);
    rf_write(0x43, 0x3028);
    while (mhz >= t[i].below) i++;
    op = t[i].corr == 255u ? 0x72u : 0x73u + 3u - t[i].corr; d = t[i].corr == 255u ? 3u : 1u;
    rf_write(0x78, (op << 8) | (op - d));
    rf_write(0x4F, cp4819 ? 0x302Fu : t[i].nz == 0 ? 0x2F2Eu : t[i].nz == 1u ? 0x2827u : 0x2928u);
    rf_write(0x51, 0x9000); rf_write(0x07, 0x0471); rf_write(0x07, 0x21CD); rf_write(0x52, 0x0049);
    if (!cp4819) { rf_write(0x25, 0xADA0); rf_write(0x30, 0x0200); }
    rf_write(0x30, 0xBFF1u);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    R32(GPIOC + BSRR) = f < 30000000u ? RX_A : RX_B;
}
/* WaveX pa_reg: the radio's own factory power table (bias per band/row/frequency in the internal flash at 0xF000) */
static uint32_t pa_bias(uint32_t a, uint32_t p)    /* a: band/frequency cell of the high row; row p: 0 low, 1 mid, 2 high */
{
    static const uint8_t fb[3] = { 0x64u, 0x96u, 0xC8u };
    uint32_t v = 0;
    if (cal_ok) { uint8_t c; fl_read(0, a + ((2u - p) << 6), &c, 1); v = c; }   /* rows 64 bytes apart: high 0xF000, mid 0xF040, low 0xF080 */
    return (v >= 0x20u && v < 0xFFu) ? v : fb[p];
}
/* BK4819 reg 0x36 = (PA bias << 8) | PA control/gain byte. v0.47 (v0.46 measured on a UV-32 into a dummy load:
   Low*5/8 | 0xD7 = 0.35 W on the RD106P, (Low+Mid)/2 | 0xD7 = 6.4-6.8 W, High | 0xFF = 10.9-11.5 W): the 0.1W and 0.4W
   steps now use the low row's gain byte 0xD7 as well, so every step below Max sits on the same gain */
static uint32_t pa_reg(uint32_t f, uint32_t step)
{
    uint32_t r, mhz = udiv(f, 100000, &r), b, i, lo;
    if (f < 19000000u) b = 1, i = mhz > 130u ? udiv(mhz - 130u, 3, &r) : 0; else b = 0, i = mhz > 400u ? udiv(mhz - 400u, 10, &r) : 0;
    if (i > (b == 1u ? 15u : 12u)) i = b == 1u ? 15u : 12u;
    f = 0xF000u + b * 16u + i; lo = pa_bias(f, 0);
    if (step == 0u) return ((lo * 9u / 16u) << 8) | 0xD7u;     /* 0.1W: 9/16 low bias (was 1/4 low bias, 0x57) */
    if (step == 1u) return ((lo * 13u / 20u) << 8) | 0xD7u;     /* 0.4W: 13/20 low bias (v0.48.0; 5/8 measured 0.32 W on the RD106P) */
    if (step == 2u) return ((lo * 4u / 5u) << 8) | 0xD7u;      /* 1.6W: 4/5 low bias (between 5/8 = 0.35 W and Low = 4.8 W) */
    if (step == 3u) return (((lo + pa_bias(f, 1)) >> 1) << 8) | 0xD7u;   /* 6.4W: halfway low..mid bias (was mid, 8.4 W) */
    return (pa_bias(f, 2) << 8) | 0xFFu;                       /* Max: the factory high row (unchanged) */
}
static uint32_t tx_band_ok(uint32_t f) { return (uint32_t)ub_tx_band_ok(f, S.region); }
static void tx_on(uint32_t f, uint32_t step)  /* WaveX tx_start for a plain channel (no tones) */
{
    R32(GPIOC + BRR) = SPK;
    rf_write(0x47, cp4819 ? 0x6040u : 0x6042u);
    rf_write(0x24, 0x0000);
    if (!cp4819) { rf_write(0x31, rf_read(0x31) & 0xFFFEu); rf_write(0x42, 0x6B5A); rf_write(0x2B, 0x0000u); rf_write(0x7E, 0x303Eu); }
    rf_write(0x2A, 0x7400);
    rf_write(0x70, 0x0000);
    R32(GPIOC + BRR) = RX_A | RX_B | TX_A | TX_B;
    rf_write(0x37, cp4819 ? 0x1D0Fu : 0x9D1Fu);
    rf_write(0x30, 0x0000);
    rf_freq(f);
    rf_write(0x43, 0x3028);
    if (cp4819) { rf_write(0x40, 0x34EA); rf_band = 0xFF; } else rf_write(0x30, rf_read(0x30) | 4u);
    tx_r40 = rf_read(0x40);
    rf_write(0x51, 0x0000); rf_write(0x52, rf_read(0x52) & 0x1FFFu); rf_write(0x51, 0x0000);
    rf_write(0x7D, (rf_read(0x7D) & 0xFFC0u) | (cal_mic ? cal_mic : 0x1Cu));
    rf_write(0x31, rf_read(0x31) & ~8u);
    if (!cp4819) rf_write(0x30, 0x0200);
    rf_write(0x30, 0xC1FE);
    if (cp4819) rf_write(0x50, 0x3B18);
    rf_write(0x36, pa_reg(f, step));
    R32(GPIOC + BSRR) = (f < 30000000u ? TX_B : TX_A) | (S.led_off ? 0u : (1u << 6));
    txing = 1;
}
static void tx_off(void)                      /* WaveX tx_stop, then back to sleep */
{
    rf_write(0x36, 0x007F);
    R32(GPIOC + BRR) = TX_A | TX_B | (1u << 6);
    rf_write(0x30, 0x0000);
    if (!cp4819) rf_write(0x40, tx_r40);
    txing = 0;
    rf_sleep();
}
/* AFSK 1200: WaveX ap_send's tone generator (0x71 = Hz x 10.3245) switched every 1/1200 s by SysTick */
static uint32_t ap_t;
static void ap_wait_bit(void)
{
#ifdef UB_HOST
    return;
#endif
    uint32_t left = 80000u;
    while (left) {
        uint32_t now = SYST_CVR, d = ap_t >= now ? ap_t - now : ap_t + 96000u - now;
        if (d >= left) { ap_t = ap_t >= left ? ap_t - left : ap_t + 96000u - left; return; }
        left -= d; ap_t = now;
    }
}
static void ap_emit(void *ctx, uint32_t tone) { (void)ctx; rf_write(0x71, tone ? 22714u : 12389u); ap_wait_bit(); }
static uint32_t cur_freq(void) { return ub_reg_freq(S.region, S.freq_r, S.custom_f); }
static uint32_t batt_dv(void) { return (batt * 84u * 377u) >> 16; }
#ifdef UB_HOST
static uint32_t host_csma_busy, host_tx_cnt, host_last_flen, host_last_pwr;
static uint8_t host_last_frame[180];
static char host_last_tag[12];
#endif
static uint32_t csma_clear(uint32_t f)        /* listen ~0.4 s: busy when the chip's squelch says signal 3 looks running */
{
#ifdef UB_HOST
    (void)f;
    return !host_csma_busy;
#endif
    uint32_t run = 0;
    rf_rx(f);
    delay_ms(30);
    for (uint32_t i = 0; i < 20u; i++) {
        run = (rf_read(0x0C) >> 1) & 1u ? run + 1u : 0;
        if (run >= 3u) return 0;
        delay_ms(20);
    }
    return 1;
}
static void note(const char *s) { uint32_t i = 0; for (; s[i] && i < 23u; i++) msg[i] = s[i]; msg[i] = 0; msg_t = 4; }
static uint8_t fm_run; static void fm_pause(void); static void fm_resume(void);
static uint32_t batt_pct(void)
{
    uint32_t dv = batt ? batt_dv() : 0u;
    if (dv <= 64u) return 0u;
    if (dv >= 84u) return 100u;
    return (dv - 64u) * 5u;
}
/* TX banner overlay: drawn ONLY when the display is already on (!bl_dark); never wakes a sleeping screen */
static void tx_banner(uint32_t fr, uint32_t pwr, const char *tag)
{
    char b[28]; uint32_t n = 0, mhz = fr / 100000u, khz = (fr % 100000u) / 100u;
    if (bl_dark) return;
    rect(SX, SY + 22, SW, 26, C_RED);
    rect(SX + 1, SY + 23, SW - 2, 24, C_BG);
    rect(SX + 2, SY + 24, SW - 4, 22, C_RED);
    while (tag[n] && n < 8u) { b[n] = tag[n]; n++; }
    b[n++] = ' ';
    n += ub_utoa(mhz, b + n, 3); b[n++] = '.'; n += ub_utoa(khz, b + n, 3);
    b[n++] = ' ';
    { const char *pw = pow_nm[pwr % 5u]; while (*pw && n < 26u) b[n++] = *pw++; }
    b[n] = 0;
    stxt(&F_SML, SX + (SW - (int32_t)(n * 8u)) / 2, SY + 27, b, C_TEXT, C_RED);
}
static uint32_t tx_frame(const uint8_t *f, uint32_t n, uint32_t fr, uint32_t pwr, const char *tag, uint32_t mode)
{
    if (!tx_band_ok(fr)) { note(L_FREQ_BAD); return 0; }
    if (S.csma) {
        uint32_t ok = csma_clear(fr);
        if (!ok && mode == 2u) {                       /* SOS: wait briefly, then transmit anyway */
            csma_busy = 1; delay_ms(300u);
            ok = csma_clear(fr);
            if (!ok) { delay_ms(300u); ok = 1; }
        }
        if (!ok) { csma_busy = 1; rf_sleep(); note(L_CSMA_BUSY); return 0; }
    }
    csma_busy = 0;
#ifdef UB_HOST
    host_tx_cnt++; host_last_flen = n < sizeof host_last_frame ? n : sizeof host_last_frame;
    host_last_pwr = pwr;
    memcpy(host_last_frame, f, host_last_flen);
    { uint32_t ti = 0; for (; tag[ti] && ti < sizeof host_last_tag - 1u; ti++) host_last_tag[ti] = tag[ti]; host_last_tag[ti] = 0; }
#endif
    tx_banner(fr, pwr, tag);
    tx_on(fr, pwr);
    uint32_t r50 = rf_read(0x50);
    rf_write(0x50, 0xBB20); rf_write(0x70, 0xC200); rf_write(0x71, 12389); rf_write(0x50, 0x3B20);
    delay_ms(20);
    UbHdlc h = { 0, 0, ap_emit, 0, 0 };
    ap_t = SYST_CVR;
    ub_hdlc_send(&h, f, n, (txd_ms[S.txd_i % 3u] * 3u) / 20u, 3);   /* 1200 bit/s: 6.67 ms a flag */
    rf_write(0x70, 0x0000); rf_write(0x50, r50);
    tx_off();
    return 1;
}
static uint8_t active_path(void) { return S.prop_path ? ub_prop_path(S.path, bcn_seq) : S.path; }
static const char *pick_comment(void)
{
    if (S.rot_n <= 1u) return P.comment;
    for (uint32_t tries = 0; tries < 3u; tries++) {
        uint32_t idx = (rot_idx + tries) % S.rot_n;
        const char *c = idx == 0u ? P.comment : S.rot_c[idx - 1u];
        if (c[0]) { rot_idx = (idx + 1u) % S.rot_n; return c; }
    }
    return P.comment;
}
static void build_comment(char out[64])
{
    uint32_t n = 0;
    if (S.qsy_on) { n += ub_qsy_fmt(S.qsy_freq, S.qsy_tone_i, S.qsy_off_i, out); out[n++] = ' '; }
    const char *c = pick_comment();
    while (*c && n < 63u) out[n++] = *c++;
    out[n] = 0;
}
static uint32_t beacon_go(uint32_t manual)
{
    uint8_t f[180]; char call[8], cbuf[64]; uint32_t n, fr = cur_freq();
    UbPos p;
    if (!ub_call_valid(S.call)) { note(L_SET_CALL); return 0; }
    if (!g_fix) { note(L_NO_FIX); return 0; }
    memcpy(call, S.call, 8);
    memset(&p, 0, sizeof p);
    for (n = 0; n < 7; n++) p.call[n] = call[n];
    p.ssid = P.ssid; p.path = active_path(); p.sym_table = P.st; p.sym_code = P.sc; p.lat = g_lati; p.lon = g_loni;
    { uint8_t amb = S.p_ambig[S.prof & 3u];
    p.has_cse = S.tel_cse; p.course = g_course; p.speed_kn = (g_kn10 + 5u) / 10u;
    p.ambig = amb;
    p.has_alt = S.tel_alt && alt_ok && amb < 2u; p.alt_ft = alt_m < 0 ? -(int32_t)ub_ft((uint32_t)-alt_m) : (int32_t)ub_ft((uint32_t)alt_m);
    build_comment(cbuf); p.comment = cbuf;
    p.batt_dv = S.app_batt && batt ? (int)batt_dv() : -1;
    p.fmt = E.pkt_fmt < UB_NFMT ? E.pkt_fmt : UB_FMT_PLAIN;
    p.mice_msg = S.mice_msg <= 6u ? S.mice_msg : 0u; }
    n = ub_ax25_frame(&p, f);
    if (!tx_frame(f, n, fr, P.power, "TX", manual)) return 0;
    bcn_seq++;
    up_s_catchup();
    ub_beacon_sent(&BS, up_s, g_lati, g_loni, g_course);
    bcn_retry_t = 0; zone_bcn_pend = 0;
    ST.T.beacons++; ST.T.trip.beacons++; st_dirty = 1;
    /* Optional periodic APRS Telemetry (queued non-blockingly for T# + PARM/UNIT/EQNS) */
    if (S.telem_iv && p.has_alt) { /* T# requires all five numeric channels; skip if height withheld/unavailable */
        static const uint8_t tiv[4] = { 0, 5, 10, 20 };
        if (bcn_seq % tiv[S.telem_iv & 3u] == 0u) {
            int32_t am = (alt_m + 1000) / 10;
            TQ.a1 = batt ? (batt_dv() * 25u) / 10u : 0u;
            TQ.a2 = g_sats > 255u ? 255u : g_sats;
            TQ.a3 = am < 0 ? 0u : am > 255 ? 255u : (uint32_t)am;
            TQ.a4 = (kmh10 / 10u) > 255u ? 255u : (kmh10 / 10u);
            TQ.a5 = g_hdop10 > 255u ? 255u : g_hdop10;
            TQ.bits = (uint8_t)((g_fix ? 0x80u : 0u) | (S.eco ? 0x40u : 0u) | (S.auto_beacon ? 0x20u : 0u));
            TQ.path = p.path; TQ.seq = ++telem_seq;
            TQ.mask = (uint8_t)((telem_seq % 10u) == 1u ? 0x0Fu : 0x01u);
            TQ.tries = 0; TQ.next_t = up_s + 1u;
        }
    }
    note(manual ? L_TEXT("Beacon TX (man)", "Bake gesendet (PTT)") : L_TEXT("Beacon TX", "Bake gesendet"));
    return 1;
}
static uint32_t do_beacon(uint32_t manual)
{
    uint32_t fm = fm_run, ok;
    if (fm) fm_pause();
    ok = beacon_go(manual);
    if (fm) { rf_sleep(); fm_resume(); }
    if (ok) { if (man_pend == 1u) man_pend = 0; if (!bl_dark) redraw(1); }
    else if (manual && csma_busy && man_pend != 1u) { man_pend = 1u; man_until = up_s + 5u; }
    return ok;
}
static uint32_t do_status(void)
{
    uint8_t f[160]; uint32_t fm = fm_run, n, ok;
    if (!ub_call_valid(S.call)) { note(L_SET_CALL); return 0; }
    if (fm) fm_pause();
    n = ub_aprs_status_frame(S.call, P.ssid, S.path, S.status_txt[0] ? S.status_txt : "QRV UV-Beacon32", f);
    ok = tx_frame(f, n, cur_freq(), P.power, "STAT>", 1);
    if (fm) { rf_sleep(); fm_resume(); }
    if (ok) { if (man_pend == 2u) man_pend = 0; note(L_STATUS_SENT); if (!bl_dark) redraw(1); }
    else if (csma_busy && man_pend != 2u) { man_pend = 2u; man_until = up_s + 5u; }
    return ok;
}
static uint32_t do_object(void)
{
    uint8_t f[180]; uint32_t fm = fm_run, n, ok;
    if (!ub_call_valid(S.call)) { note(L_SET_CALL); return 0; }
    if (!g_fix) { note(L_NO_FIX); return 0; }
    if (fm) fm_pause();
    n = ub_aprs_object_frame_a(S.call, P.ssid, S.path, S.obj_name[0] ? S.obj_name : "POTA", utc_now(), g_lati, g_loni, P.st, P.sc, P.comment, S.p_ambig[S.prof & 3u], f);
    ok = tx_frame(f, n, cur_freq(), P.power, "OBJ", 1);
    if (fm) { rf_sleep(); fm_resume(); }
    if (ok) { if (man_pend == 3u) man_pend = 0; note(L_OBJ_SENT); if (!bl_dark) redraw(1); }
    else if (csma_busy && man_pend != 3u) { man_pend = 3u; man_until = up_s + 5u; }
    return ok;
}
static void man_tx_step(void)
{
    uint32_t ok = 0;
    if (!man_pend || txing) return;
    if (man_pend == 1u) ok = do_beacon(1);
    else if (man_pend == 2u) ok = do_status();
    else if (man_pend == 3u) ok = do_object();
    if (ok) { man_pend = 0; }
    else if (!csma_busy || up_s >= man_until) { man_pend = 0; if (csma_busy) note(L_CSMA_BUSY); }
}
static void telem_step(void)
{
    uint8_t f[180]; uint32_t b = 0, n, fm, ok;
    if (!TQ.mask || txing || up_s < TQ.next_t) return;
    if (!ub_call_valid(S.call) || !S.telem_iv || !S.tel_alt || S.p_ambig[S.prof & 3u] >= 2u) { TQ.mask = 0; return; }
    while (b < 4u && !(TQ.mask & (1u << b))) b++;
    if (b >= 4u) { TQ.mask = 0; return; }
    if (b == 0u) n = ub_aprs_telem_frame(S.call, P.ssid, TQ.path, TQ.seq, TQ.a1, TQ.a2, TQ.a3, TQ.a4, TQ.a5, TQ.bits, f);
    else n = ub_aprs_telem_meta(S.call, P.ssid, TQ.path, b - 1u, f);
    fm = fm_run; if (fm) fm_pause();
    ok = tx_frame(f, n, cur_freq(), P.power, "TLM", 0);
    if (fm) { rf_sleep(); fm_resume(); }
    if (ok) { TQ.mask &= (uint8_t)~(1u << b); TQ.tries = 0; TQ.next_t = up_s + 1u; if (!bl_dark) redraw(1); }
    else if (++TQ.tries >= 8u) { TQ.mask = 0; }
    else { TQ.next_t = up_s + 2u; }
}
static uint32_t do_sos(void)
{
    uint8_t f[180]; uint32_t fm = fm_run, n, ok, stale = 0; UbPos p;
    if (!ub_call_valid(S.call)) { note(L_SET_CALL); return 0; }
    if (!g_fix) {
        if (!ST.last_set) { note(L_SOS_NOPOS); return 0; }
        stale = 1;
    }
    memset(&p, 0, sizeof p);
    for (n = 0; n < 7; n++) p.call[n] = S.call[n];
    p.ssid = P.ssid; p.path = 0; p.sym_table = P.st; p.sym_code = P.sc;
    p.lat = stale ? ST.last_lat : g_lati; p.lon = stale ? ST.last_lon : g_loni;
    p.has_cse = !stale && S.tel_cse; p.course = g_course; p.speed_kn = (g_kn10 + 5u) / 10u;
    p.has_alt = !stale && alt_ok; p.alt_ft = alt_m < 0 ? -(int32_t)ub_ft((uint32_t)-alt_m) : (int32_t)ub_ft((uint32_t)alt_m);
    p.comment = stale ? "EMERGENCY SOS (OLD POS)" : "EMERGENCY SOS"; p.batt_dv = batt ? (int)batt_dv() : -1;
    p.fmt = UB_FMT_MICE; p.mice_msg = 7u; /* Mic-E Emergency (0,0,0), ignores privacy zones */
    if (fm) fm_pause();
    n = ub_ax25_frame(&p, f);
    ok = tx_frame(f, n, cur_freq(), 4u, "SOS!", 2u);
    if (fm) { rf_sleep(); fm_resume(); }
    if (ok) { note(L_SOS_SENT); if (!bl_dark) redraw(1); }
    return ok;
}

/* ---------------- Custom Boot Image from external SPI Flash (0x1D7000, 220x300 RGB565) ---------------- */
static void show_boot_screen(void)
{
    uint8_t hdr[16]; UbBootHdr bh; uint32_t ok = 0;
    if (!S.boot_s) return;
    fl_read(0, UB_BOOT_BASE, hdr, 16);
    if (ub_boot_hdr(hdr, &bh)) {
        /* Stream 220x300 RGB565 big-endian directly to ST7789 safe window in 256-byte chunks */
        uint8_t *buf = (uint8_t *)0x20003000u;
        uint32_t rem = UB_BOOT_PIX, off = 16u;
        uint32_t w = xf_wake();
        lcd_window(SX, SY, UB_BOOT_W, UB_BOOT_H);
        while (rem) {
            uint32_t k = rem > 256u ? 256u : rem;
            xf_read(UB_BOOT_BASE + off, buf, k);
            for (uint32_t i = 0; i < k; i++) wr_byte(buf[i]);
            off += k; rem -= k;
        }
        R32(GPIOC + BSRR) = LCD_CS;
        if (w) hw_release();
        /* Boot footer strip in bottom 26 px safe zone if flags & 1 */
        if (bh.flags & 1u) {
            const char *ver = "UV-Beacon32 v" UB_VER;
            int32_t vw = (int32_t)(sizeof("UV-Beacon32 v" UB_VER) - 1u) * 8;
            rect(SX, SB - 26, SW, 26, C_BG);
            rect(SX, SB - 26, SW, 1, C_ACCENT);
            if (ub_call_valid(S.call)) {
                stxt(&F_SML, SX + 4, SB - 20, S.call, C_ACCENT, C_BG);
                stxt(&F_SML, SR - 4 - vw, SB - 20, ver, C_DIM, C_BG);
            } else {
                stxt(&F_SML, SX + (SW - vw) / 2, SB - 20, ver, C_ACCENT, C_BG);
            }
        }
        ok = 1;
    }
    if (!ok) {
        /* Crisp Avionics fallback splash */
        lcd_clear();
        rect(SX + 8, SY + 60, SW - 16, 1, C_ACCENT);
        rect(SX + 8, SY + 185, SW - 16, 1, C_ACCENT);
        stxt(&F_MED, SX + 34, SY + 86, "UV-BEACON32", C_ACCENT, C_BG);
        stxt(&F_SML, SX + 36, SY + 118, "AVIONICS APRS v" UB_VER, C_TEXT, C_BG);
        stxt(&F_SML, SX + 46, SY + 142, ub_call_valid(S.call) ? S.call : "DC7LR  [" UB_LANG_CODE "]", C_GREEN, C_BG);
        stxt(&F_SML, SX + 20, SY + 200, "drivers: WaveX (GPL-3)", C_DIM, C_BG);
    }
    bl_on();
    /* Wait up to S.boot_s seconds; any key skips immediately */
    for (uint32_t ms = 0; ms < (uint32_t)S.boot_s * 1000u; ms += 10u) {
        delay_ms(10);
        if (scan() != K_NONE) break;
    }
}
