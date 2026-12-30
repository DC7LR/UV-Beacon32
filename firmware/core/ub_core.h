/* UV-Beacon32 portable core: APRS/AX.25, Smart Beaconing, geo, Auto-Sun, trip stats, flash layout, GPX.
 * Pure C, no libc: compiled for the radio (Cortex-M0) and for the host test suite.
 * Copyright (C) 2026 DC7LR. GPL-3.0-or-later. Hardware knowledge and protocols credited to WaveX (GPL-3.0). */
#ifndef UB_CORE_H
#define UB_CORE_H
#include <stdint.h>

/* ---------- math (own float approximations, identical on host and radio) ---------- */
float ub_sqrtf(float x);
float ub_sinf(float x);
float ub_cosf(float x);
float ub_atan2f(float y, float x);
float ub_asinf(float x);
#define UB_PI 3.14159265f
#define UB_DEG (UB_PI / 180.0f)

/* positions: 1/10000 minute of arc (WaveX format), south/west negative */
#define UB_U_PER_DEG 600000
uint32_t ub_dist_m(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);   /* haversine, metres */
uint32_t ub_bearing(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2);  /* degrees 0..359 */
uint32_t ub_arrow8(uint32_t bearing, uint32_t heading);                       /* 0..7 relative arrow (0 = ahead) */
void ub_to_grid(int32_t lat, int32_t lon, char out[7]);
void ub_to_grid10(int32_t lat, int32_t lon, char out[11]);                    /* v0.45: 10-character locator */
int32_t ub_alt_smooth(int32_t *f16, int32_t alt);                             /* v0.45: GPS altitude low-pass; *f16 = UB_ALT_START starts it */
#define UB_ALT_START (-2147483647 - 1)
#define UB_ALT_HYST 10                                                       /* metres of change before gain/loss count */
int ub_from_grid(const char *g, int32_t *lat, int32_t *lon);                  /* 1 ok; centre of the square */

/* ---------- time ---------- */
void ub_civil(uint32_t ut, uint32_t *y, uint32_t *mo, uint32_t *d, uint32_t *h, uint32_t *mi, uint32_t *s, uint32_t *wday);
uint32_t ub_unix(uint32_t y, uint32_t mo, uint32_t d, uint32_t h, uint32_t mi, uint32_t s);

/* ---------- Auto-Sun ---------- */
float ub_sun_elev(uint32_t ut, int32_t lat, int32_t lon);   /* degrees */
int ub_is_day(uint32_t ut, int32_t lat, int32_t lon, int was_day); /* with 1 degree hysteresis around -0.833 */
#define UB_SUN_NONE 0xFFFFu                        /* sunrise/sunset unknown: no time, or polar day / polar night */
int ub_sun_times(uint32_t utc_now, int32_t tz_sec, int32_t lat, int32_t lon, uint16_t *rise_min, uint16_t *set_min);
                                                   /* today's local sunrise/sunset, minutes since local midnight (0..1439),
                                                      from the -0.833 degree crossings of ub_sun_elev; 1 = both found */

/* ---------- APRS / AX.25 ---------- */
typedef struct {
    char call[7]; uint8_t ssid; uint8_t path;      /* 0 WIDE1-1,WIDE2-1  1 WIDE1-1  2 WIDE2-1  3 direct */
    char sym_table, sym_code;
    int32_t lat, lon; int has_cse; uint32_t course, speed_kn; int has_alt; int32_t alt_ft;
    const char *comment; int batt_dv;              /* battery decivolts, <0 = not appended */
    uint32_t fmt;                                  /* v0.42: UB_FMT_PLAIN / COMP / MICE */
    uint8_t mice_msg;                              /* v0.50: 0 En Route .. 6 Off Duty, 7 EMERGENCY */
    uint8_t ambig;                                 /* v0.52: APRS position ambiguity 0 (exact) .. 4 digits */
} UbPos;
void ub_ambig_fmt(int32_t lat, int32_t lon, uint8_t ambig, char out[20]); /* "DDMM.mmN DDDMM.mmE" preview */
uint32_t ub_aprs_info(const UbPos *p, uint8_t *out);           /* APRS information field */
uint32_t ub_ax25_frame(const UbPos *p, uint8_t *f);            /* full UI frame incl. FCS (low byte first) */
uint16_t ub_fcs(const uint8_t *p, uint32_t n);                 /* CRC-16/X.25 */
int ub_call_valid(const char *c);                              /* 1 if a real callsign (not N0CALL/empty) */
/* HDLC: flags + bit stuffing + NRZI. Calls emit(tone) once per bit (tone 0 = 1200 Hz mark, 1 = 2200 Hz space). */
typedef struct { uint32_t ones, tone; void (*emit)(void *ctx, uint32_t tone); void *ctx; uint32_t bits; } UbHdlc;
void ub_hdlc_byte(UbHdlc *h, uint32_t v, uint32_t stuff);
void ub_hdlc_send(UbHdlc *h, const uint8_t *f, uint32_t n, uint32_t head_flags, uint32_t tail_flags);

/* ---------- Smart Beaconing + privacy zones ---------- */
typedef struct { int32_t lat, lon; uint16_t radius_m; } UbZone;  /* radius 0 = off */
typedef struct {
    uint16_t radius_m, min_iv_s; uint32_t standstill_s; uint8_t corner_deg, corner_kmh, corner_min_s;   /* standstill_s: up to 86400 (24 h); corner_min_s 0 -> UB_CORNER_MIN_S */
} UbBeaconCfg;
typedef struct { uint32_t last_t; int32_t lat, lon; uint32_t course; uint8_t have; } UbBeaconState;
#define UB_CORNER_MIN_S 8u   /* v0.46: a corner may beacon 8 s after the last beacon (distance/standstill still wait min_iv_s); corner_deg 0 = Off */
enum { UB_B_NONE, UB_B_FIRST, UB_B_DIST, UB_B_CORNER, UB_B_STAND, UB_B_QUIET, UB_B_WAIT };
int ub_in_zone(const UbZone *z, int32_t lat, int32_t lon);
#define UB_ZONE_HYST_M 30u
int ub_in_zone_hyst(const UbZone *zones, uint32_t nz, int32_t lat, int32_t lon, int was_in);
int ub_beacon_decide(const UbBeaconCfg *c, const UbBeaconState *s, uint32_t now, int32_t lat, int32_t lon,
                     uint32_t speed_kmh, uint32_t course, const UbZone *zones, uint32_t nzones);
void ub_beacon_sent(UbBeaconState *s, uint32_t now, int32_t lat, int32_t lon, uint32_t course);

/* ---------- trip statistics (drift filtered) ---------- */
typedef struct {
    uint32_t start_utc, dist_m, moving_s, active_s, beacons;
    uint16_t max_kmh10; int16_t alt_min, alt_max; uint16_t gain_m, loss_m;
    int32_t anc_lat, anc_lon; int16_t alt_ref; uint8_t has_anc, has_alt; uint8_t pad;
} UbTrip;   /* 40 bytes */
void ub_trip_reset(UbTrip *t, uint32_t utc);
uint32_t ub_trip_update(UbTrip *t, int32_t lat, int32_t lon, int fix, uint32_t kmh10, int has_alt, int32_t alt_m); /* returns metres added (1 s step) */
uint32_t ub_trip_avg_kmh10(const UbTrip *t);

/* ---------- external SPI NOR layout (everything >= 0x170000) ---------- */
#define UB_FLASH_MIN   0x170000u
#define UB_FLASH_END   0x200000u
#define UB_SECTOR      0x1000u
#define UB_SET_BASE    0x170000u   /* 2 sectors: settings journal, 512-byte records */
#define UB_SET_SECT    2u
#define UB_SET_REC     512u
#define UB_STAT_BASE   0x172000u   /* 2 sectors: odometer/current-trip journal, 128-byte records */
#define UB_STAT_SECT   2u
#define UB_STAT_REC    128u
#define UB_HIST_BASE   0x174000u   /* 12 sectors: saved trip history, 64-byte records (768 trips) */
#define UB_HIST_SECT   12u
#define UB_HIST_REC    64u
#define UB_GPX_BASE    0x180000u   /* 128 sectors = 512 KB: GPX ring, 16-byte sector head + 255 x 16-byte points */
#define UB_GPX_SECT    87u    /* v0.50: 87 sectors (348 KB = 22185 pts); 0x1D7000.. holds 132 KB boot image + extras + route */
#define UB_BOOT_BASE   0x1D7000u /* 33 sectors = 132 KB: 16-byte header + 220x300 RGB565 boot image */
#define UB_BOOT_SECT   33u
#define UB_BOOT_SIZE   0x21000u
#define UB_BOOT_W      220u
#define UB_BOOT_H      300u
#define UB_BOOT_PIX    (UB_BOOT_W * UB_BOOT_H * 2u)
#define UB_GPX_PER     255u
typedef struct {
    void (*read)(void *ctx, uint32_t a, uint8_t *d, uint32_t n);
    int (*erase)(void *ctx, uint32_t a);                 /* 4 KB sector */
    int (*prog)(void *ctx, uint32_t a, const uint8_t *d, uint32_t n);  /* within one 256-byte page */
    void *ctx;
} UbFlash;
int ub_fl_erase(const UbFlash *f, uint32_t a);                         /* refuse < UB_FLASH_MIN */
int ub_fl_write(const UbFlash *f, uint32_t a, const uint8_t *d, uint32_t n);
/* journal: wear-levelled ring of records {magic u32, seq u32, ver u16, len u16, payload, crc16} */
typedef struct { uint32_t base, sectors, rec, magic; uint16_t ver; uint32_t seq, slot; int found; } UbJournal;
#define UB_J_HEAD 12u
int ub_j_load(const UbFlash *f, UbJournal *j, void *payload, uint32_t len);   /* 1 = latest valid copied */
int ub_j_save(const UbFlash *f, UbJournal *j, const void *payload, uint32_t len);
uint32_t ub_j_count(const UbFlash *f, const UbJournal *j, uint32_t len);                      /* valid records (history) */
int ub_j_get(const UbFlash *f, const UbJournal *j, uint32_t back, void *payload, uint32_t len); /* 0 = newest */
/* GPX ring */
typedef struct { uint32_t utc; int32_t lat, lon; int16_t alt_m; uint8_t kmh, flags; } UbPoint;  /* 16 bytes */
typedef struct { uint32_t head_sect, head_idx, sect_seq; int any; } UbGpx;
void ub_gpx_scan(const UbFlash *f, UbGpx *g);
int ub_gpx_add(const UbFlash *f, UbGpx *g, const UbPoint *p);
uint32_t ub_gpx_count(const UbFlash *f, const UbGpx *g);
int ub_gpx_clear(const UbFlash *f, UbGpx *g);
uint32_t ub_gpx_fmt_point(const UbPoint *p, char *out);        /* one <trkpt> line */
uint16_t ub_crc16x(const uint8_t *p, uint32_t n);

/* ---------- small formatting ---------- */
uint32_t ub_utoa(uint32_t v, char *o, uint32_t minw);
/* ---------- display safe area (v0.2): the UV-32's bezel covers ~8-10 px on all four sides ---------- */
#define UB_LCD_W   240
#define UB_LCD_H   320
#define UB_SAFE    10
#define UB_SAFE_X  UB_SAFE
#define UB_SAFE_Y  UB_SAFE
#define UB_SAFE_W  (UB_LCD_W - 2 * UB_SAFE)
#define UB_SAFE_H  (UB_LCD_H - 2 * UB_SAFE)
int ub_clip_safe(int32_t *x, int32_t *y, int32_t *w, int32_t *h);   /* clip a rectangle to the safe area; 0 = nothing left */

/* ---------- compass / heading (GPS course over ground: the UV-32 has no magnetometer) ---------- */
int32_t ub_isin(int32_t deg);                                  /* sin x 1024 */
int32_t ub_icos(int32_t deg);
void ub_polar(int32_t deg, int32_t r, int32_t *dx, int32_t *dy); /* screen offset: 0 = up, clockwise */
const char *ub_card16(uint32_t deg);                           /* "N", "NNE", ... */
void ub_fmt_deg3(int valid, uint32_t deg, char out[4]);        /* "045" or "---" */
int ub_heading_valid(int fix, int valid, uint32_t kmh10);       /* heading shown only with fix + course data + moving (>= 2 km/h) */
uint32_t ub_rose_angle(uint32_t mark, uint32_t heading, int heading_up); /* where a rose mark is drawn */

/* ---------- odometer totals + current trip (day counter) ---------- */
typedef struct { uint32_t odo_m, beacons; UbTrip trip; } UbTotals;
void ub_trip_day_reset(UbTotals *t, uint32_t utc);             /* clears the current trip only: odo_m and beacons stay */

/* ---------- standstill beacon intervals (minutes; index stored in settings, 0..3 are the v1 values) ---------- */
#define UB_NSTAND 12
extern const uint16_t ub_stand_min[UB_NSTAND];                 /* Off,15,30,60 min, 2,4,6,8,10,12,18,24 h */
#define UB_STAND_S(i) ((uint32_t)ub_stand_min[(i) % UB_NSTAND] * 60u)

/* ---------- units: metric / imperial for every on-screen readout (RF packets stay APRS: feet, knots) ---------- */
uint32_t ub_ft(uint32_t m);                                    /* metres -> feet, rounded */
uint32_t ub_yd(uint32_t m);                                    /* metres -> yards, rounded */
int32_t ub_alt_conv(int32_t m, int imperial);                  /* altitude in the display unit (m or ft) */
uint32_t ub_speed10(uint32_t kmh10, int imperial);             /* tenths of km/h -> tenths of km/h or mph */
uint32_t ub_dist_fmt(uint32_t m, int imperial, int compact, char *out);   /* "850 m" "12.34 km" / "98 ft" "273 yd" "1.24 mi"; returns length */
uint32_t ub_alt_fmt(int32_t m, int imperial, char *out);       /* "523 m" / "1716 ft" */
const char *ub_alt_unit(int imperial);                         /* "m" / "ft" */
const char *ub_speed_unit(int imperial);                       /* "km/h" / "mph" */
const char *ub_alt_help(int imperial, int line);               /* two help lines for "Send altitude", <= 27 chars */

/* ---------- settings (journal payload) ---------- */
#define UB_NSYM 12
extern const char ub_sym_tab[UB_NSYM][3];
extern const char *const ub_sym_nm[UB_NSYM];
uint32_t ub_sym_index(char st, char sc);
typedef struct { char name[8]; char st, sc; uint8_t ssid, radius_i, power, pad; char comment[36]; } UbProfile;  /* 50 */
typedef struct { int32_t lat, lon; uint8_t radius_i, set, pad[2]; } UbCfgZone;                                  /* 12 */
#define UB_ZNAME 13                                            /* 12 characters + NUL */
typedef struct {
    char call[8]; uint8_t prof, freq_i, path, tel_cse, tel_alt, app_batt, min_iv_i, stand_i;
    uint8_t corner_deg, corner_kmh, csma, txd_i, theme, disp_i, bright, h12;
    int8_t tz_half; uint8_t imperial, lowbatt_dv, eco, gpx_on, keylock, knob_off, pad[1];
    uint32_t custom_f;
    UbProfile p[4]; UbCfgZone z[2];
    /* added in config version 2 (UV-Beacon32 0.2): free-text zone names, compass mode */
    char zname[2][UB_ZNAME]; uint8_t compass_up, cfg_ver;
    /* added in config version 3 (UV-Beacon32 0.3): zones 3 + 4 with renameable names, master auto-beacon switch */
    UbCfgZone z34[2]; char zname34[2][UB_ZNAME]; uint8_t auto_beacon, pad3;
    /* added in config version 4 (UV-Beacon32 0.50): Avionics UI, geoid, LED off, boot img, QSY, APRS-TX, side keys */
    uint8_t led_off; int8_t geoid_off; uint8_t geoid_mode, boot_s, dim_s_i, bcn_mode, fixed_iv_i, prop_path;
    uint8_t timeslot, mice_msg, telem_iv, zone_bcn, side1_act, side2_act, qsy_on, qsy_tone_i;
    uint8_t qsy_off_i, rot_n, eco_key_rst, pad4;
    uint32_t qsy_freq;
    char status_txt[28]; char obj_name[10]; char rot_c[2][28]; uint8_t pad5[2];
    /* added in config version 5 (UV-Beacon32 0.52.0): per-profile SmartBeacon + ambiguity, IARU region + freq */
    uint8_t p_min_iv_i[4], p_stand_i[4], p_cdeg[4], p_ckmh[4], p_cmin_s[4], p_ambig[4];
    uint8_t region, freq_r, pad6[2];
} UbSettings;
#define UB_CFG_VER 5u
#define UB_NZONES 4u
#define UB_CFG_V4_SIZE ((uint32_t)__builtin_offsetof(UbSettings, p_min_iv_i)) /* 460: the v4 record is this prefix */
#define UB_CFG_V3_SIZE ((uint32_t)__builtin_offsetof(UbSettings, led_off))    /* 340: the v3 record is this prefix */
#define UB_CFG_V2_SIZE ((uint32_t)__builtin_offsetof(UbSettings, z34))        /* 288: the v2 record is this prefix */
#define UB_CFG_V1_SIZE ((uint32_t)__builtin_offsetof(UbSettings, zname))      /* 260: the v1 record is this prefix */
_Static_assert(sizeof(UbSettings) == 488, "settings layout");
_Static_assert(__builtin_offsetof(UbSettings, p_min_iv_i) == 460, "v4 prefix");
_Static_assert(sizeof(UbSettings) + UB_J_HEAD + 2u <= UB_SET_REC, "fits 512B journal");
void ub_sb_profile_defaults(UbSettings *s, uint32_t pi);       /* v0.52: recommended SmartBeacon defaults for one profile */
_Static_assert(__builtin_offsetof(UbSettings, led_off) == 340, "v3 prefix");
_Static_assert(__builtin_offsetof(UbSettings, z34) == 288, "v2 prefix");
_Static_assert(__builtin_offsetof(UbSettings, zname) == 260, "v1 prefix");
void ub_cfg_defaults(UbSettings *s);
void ub_cfg_sanitize(UbSettings *s);                           /* clamp units (0 metric / 1 imperial) and standstill index */
void ub_zone_name_set(UbSettings *s, uint32_t zi, const char *src); /* zones 0/1 fixed Home/Work; 2/3 printable, trimmed, max 12, empty = "Zone 3"/"Zone 4" */
const char *ub_zone_name(const UbSettings *s, uint32_t zi);
UbCfgZone *ub_zone(UbSettings *s, uint32_t zi);                /* zi 0..3 */
extern const uint16_t ub_zone_m[5];                            /* Off, 250 m, 500 m, 1 km, 2 km */
uint32_t ub_cfg_zones(const UbSettings *s, UbZone out[UB_NZONES]); /* runtime quiet zones (radius 0 = off); returns 4 */
int ub_cfg_migrate(UbSettings *s, uint32_t from_ver);          /* s holds a loaded v1 / v2 prefix; 1 = migrated to v3 */
int ub_cfg_load(const UbFlash *f, UbJournal *j, UbSettings *s); /* 3 = v3 loaded, 2 = v2 / 1 = v1 migrated + saved, 0 = defaults */
int ub_auto_gate(uint32_t auto_on, uint32_t reason);           /* 1 = automatic beacon may go out (master switch + decision) */
void ub_fmt_sats(int gps_on, uint32_t sats, char out[3]);       /* "08", "--" when the GPS is off */
void ub_lubber(int32_t cx, int32_t cy, int32_t r, int32_t v[6]); /* fixed travel-direction triangle at 12 o'clock: apex x,y, left, right */

/* ---------------- offline map packs (UBM3) ---------------- */
#define UB_FLASH_BYTES 122880u
#define UB_MAP_PAGE 2048u
#define UB_MAP_HDR 48u
enum { UB_ML_BORDER = 1, UB_ML_FOREST, UB_ML_MOTOR, UB_ML_FED, UB_ML_MINOR, UB_ML_PLACE };
typedef struct {
    const uint8_t *p; uint32_t len; int32_t lat0, lon0; uint16_t step, w, h, kos;
    uint8_t tier, region, nlayers; char name[16];
} UbMap;
uint32_t ub_map_region(uint32_t fw_bytes);                     /* map area offset: firmware rounded up to 2 KB */
uint32_t ub_map_free(uint32_t fw_bytes);                       /* bytes left for maps (0 if the firmware is too big) */
uint32_t ub_map_tier(uint32_t nstates);                        /* 1..4 states -> tier 1..4, else 0 */
uint32_t ub_map_budget(uint32_t fw_bytes, uint32_t nstates);   /* max bytes per state pack */
int ub_map_parse(const uint8_t *p, uint32_t avail, UbMap *m);  /* 1 = valid header, length and CRC */
uint32_t ub_map_scan(const uint8_t *base, uint32_t avail, UbMap *out, uint32_t max);
int ub_map_layer(const UbMap *m, uint32_t i, uint32_t *type, uint32_t *count, const uint8_t **data);
typedef void (*UbMapPt)(void *ctx, int32_t x, int32_t y, uint32_t first);
const uint8_t *ub_map_line(const uint8_t *p, const uint8_t *end, UbMapPt cb, void *ctx); /* one polyline; NULL on error */
const uint8_t *ub_map_place(const uint8_t *p, const uint8_t *end, int32_t *x, int32_t *y, uint32_t *rank, char name[16]);
void ub_map_project(const UbMap *m, int32_t lat, int32_t lon, int32_t *qx, int32_t *qy); /* 1e-4 arcmin -> map units */

/* ---------------- v0.4: map scale bar, label collision, BLE config + OTA checks ---------------- */
uint32_t ub_map_mm_px(uint32_t step, int32_t zm);               /* ground millimetres per pixel at zoom factor zm (px/unit x 256) */
uint32_t ub_scale_pick(uint32_t mm_px, int imperial, uint32_t maxpx, char *out); /* longest 1-2-5 distance <= maxpx: "500 m", "2 km", "1 mi"; returns px */
typedef struct { int16_t x, y, w, h; } UbLbl;
int ub_lbl_overlap(const UbLbl *a, const UbLbl *b);
int ub_lbl_place(UbLbl *box, uint32_t *n, uint32_t max, int32_t x, int32_t y, int32_t w, int32_t h); /* 1 = free, box added */
uint32_t ub_crc32(uint32_t c, const uint8_t *p, uint32_t n);
enum { UB_OTA_OK, UB_OTA_LEN, UB_OTA_BATT };
int ub_ota_check(uint32_t len, uint32_t batt_dv);
enum { UB_BS_CALL = 1, UB_BS_SSID, UB_BS_FREQ, UB_BS_CFREQ, UB_BS_AUTOB, UB_BS_SYM, UB_BS_PROF, UB_BS_UNITS, UB_BS_THEME, UB_BS_PATH,
       UB_BS_POWER, UB_BS_COMMENT, UB_BS_ZONE, UB_BS_ZNAME,
       /* v0.41: every remaining setting, so the web page can browse and write the whole config */
       UB_BS_PNAME, UB_BS_BATT, UB_BS_TELCSE, UB_BS_TELALT, UB_BS_RADIUS, UB_BS_MINIV, UB_BS_STAND, UB_BS_CDEG, UB_BS_CKMH,
       UB_BS_CSMA, UB_BS_TXD, UB_BS_COMPASS, UB_BS_DISP, UB_BS_BRIGHT, UB_BS_TZ, UB_BS_H12, UB_BS_LOWB, UB_BS_ECO, UB_BS_GPX,
       UB_BS_KEYLOCK, UB_BS_N };
uint8_t *ub_cfg_simple_byte(UbSettings *s,uint32_t id); /* NULL or the byte addressed by a simple unsigned setting */
int ub_ble_set(UbSettings *s, uint32_t id, const uint8_t *v, uint32_t n); /* one validated settings field over BLE; 1 = applied */

/* ---------------- v0.41: time + position reference (live GPS first, BLE sync from the web page as fallback) ---------------- */
#define UB_UNIX_MIN 1704067200u                    /* 2024-01-01 00:00 UTC: anything older is not a real clock */
#define UB_UNIX_MAX 4102444800u                    /* 2100-01-01 */
#define UB_GPS_LIVE_S 10u                          /* GPS time counts as live for 10 s after the last valid sentence */
enum { UB_CLK_NONE, UB_CLK_BLE, UB_CLK_GPSW, UB_CLK_GPS };   /* GPSW = GPS time without fix / valid flag (module RTC) */
typedef struct { uint32_t base, up, src, gps_up; } UbClock;   /* utc = base + (uptime - up) */
uint32_t ub_clk_now(const UbClock *c, uint32_t up);           /* 0 = no time yet */
int ub_clk_gps_live(const UbClock *c, uint32_t up);
void ub_clk_gps(UbClock *c, uint32_t utc, uint32_t up, int valid); /* GPS time: valid always wins, weak only when nothing better */
int ub_clk_ble(UbClock *c, uint32_t utc, uint32_t up);        /* 1 taken, 0 refused (live GPS time), -1 out of range */
enum { UB_SY_TIME_OK = 1, UB_SY_TIME_GPS = 2, UB_SY_POS_OK = 4, UB_SY_POS_GPS = 8, UB_SY_BAD = 0x80 };
#define UB_SYNC_TIME 1u                            /* T payload: utc u32 LE [flags u8 [lat i32 LE, lon i32 LE in 1e-6 deg]] */
#define UB_SYNC_POS  2u
int32_t ub_e6_to_u(int32_t e6);                    /* 1e-6 degree -> 1/10000 arc minute */
uint32_t ub_sync_apply(UbClock *c, const uint8_t *v, uint32_t n, uint32_t up, int gps_fix, int32_t *lat, int32_t *lon, uint8_t *pos_set);
const char *ub_wday_de(uint32_t wd);               /* 0 = Sunday -> "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" */
uint32_t ub_hm_fmt(uint32_t min, int h12, char *out); /* minutes of the day -> "HH:MM" / "hh:mmam"; >1439 -> "--:--"; returns length */
/* ---------------- v0.42: Maidenhead 4/6/8/10, packet formats, target + extras, GPX route, altitude profile ---------------- */
int ub_from_grid_n(const char *g, int32_t *lat, int32_t *lon);   /* 4, 6, 8 or 10 characters (NUL-terminated); centre of the square; returns length or 0 */
enum { UB_FMT_PLAIN, UB_FMT_COMP, UB_FMT_MICE, UB_NFMT };        /* APRS position: uncompressed (default), compressed (base91), Mic-E */
uint32_t ub_b91(uint32_t v, uint32_t n, uint8_t *o);           /* n base-91 digits (char = value + 33), most significant first */
uint32_t ub_mice_dest(const UbPos *p, char dest[7]);            /* Mic-E destination (latitude, N/S, lon offset, W/E, msg "En Route") */
typedef struct { char tgt[11]; uint8_t pkt_fmt; int32_t tgt_lat, tgt_lon; uint8_t tgt_set, ver; uint16_t fm_f, fm_pre[4]; } UbExtra;   /* 32 bytes, journal "BXTR" */
_Static_assert(sizeof(UbExtra) == 32, "extras layout");
void ub_ext_defaults(UbExtra *e);
enum { UB_BS_TARGET = 35, UB_BS_PKTF = 36 };                    /* BLE setters for the extras (after UB_BS_KEYLOCK = 34) */
int ub_ext_set(UbExtra *e, uint32_t id, const uint8_t *v, uint32_t n);   /* target locator (0 bytes = clear) / packet format; 1 = applied */
/* external SPI NOR (v0.42): the GPX ring gives its top 8 sectors to the extras journal + the uploaded GPX route */
#define UB_EXT_BASE    0x1F8000u   /* 2 sectors: extras journal, 64-byte records */
#define UB_EXT_SECT    2u
#define UB_EXT_REC     64u
#define UB_RT_BASE     0x1FA000u   /* 6 sectors = 24 KB: route header (16 bytes) + points (lat, lon int32 LE) */
#define UB_RT_SIZE     0x6000u
#define UB_RT_MAXPTS   ((UB_RT_SIZE - 16u) / 8u)                 /* 3070 points */
typedef struct { uint32_t n; uint16_t crc; } UbRoute;
int ub_rt_hdr(const uint8_t h[16], UbRoute *r);                  /* "UBRT" ver 1, count, CRC16 of the points; 1 = valid */
void ub_rt_mkhdr(uint32_t n, uint16_t crc, uint8_t h[16]);
int ub_rt_write_ok(uint32_t off, uint32_t n);                    /* 1 = chunk stays inside the route region and one 256-byte page */
#define UB_PROF_N 88u                                            /* altitude profile: last 88 samples (one per 20 s with altitude) */
typedef struct { int16_t a[UB_PROF_N]; uint8_t n, head; } UbProf;
void ub_prof_add(UbProf *p, int32_t alt_m);
int16_t ub_prof_get(const UbProf *p, uint32_t i);                /* i = 0 oldest .. n-1 newest */
void ub_prof_range(const UbProf *p, int32_t *lo, int32_t *hi);  /* min/max, widened to at least 20 m */
uint32_t ub_prof_px(int32_t a, int32_t lo, int32_t hi, uint32_t h);   /* bar height 1..h */
/* ---------------- v0.50: geoid, 8-char grid, QSY, Status/Object/Telemetry, Mic-E, PropPath, Timeslot, Speedo, BootImg ---------------- */
void ub_to_grid8(int32_t lat, int32_t lon, char out[9]);
int32_t ub_geoid_m(int32_t lat, int32_t lon);                                /* EGM96 coarse bilinear undulation in metres */
int32_t ub_alt_geoid(int32_t raw_m, int32_t lat, int32_t lon, uint32_t mode, int32_t manual_off, int has_nmea_geoid);
#define UB_NCTCSS 39u
extern const uint16_t ub_ctcss_t10[UB_NCTCSS];                               /* 0 = none, 670..2503 = 67.0..250.3 Hz */
#define UB_NQSYOFF 7u
extern const int16_t ub_qsy_off[UB_NQSYOFF];                                 /* 0, -60, +60, -760, +760, -500, +500 (10 kHz steps) */
uint32_t ub_qsy_fmt(uint32_t freq_10hz, uint32_t tone_i, uint32_t off_i, char *out);
uint32_t ub_comment_max(uint8_t fmt, int has_cse, int has_alt, uint32_t qsy_len);
uint32_t ub_ax25_raw(const char *dest, const char *call, uint8_t ssid, uint8_t path, const uint8_t *info, uint32_t ilen, uint8_t *f);
uint32_t ub_aprs_status_frame(const char *call, uint8_t ssid, uint8_t path, const char *status, uint8_t *f);
uint32_t ub_aprs_object_frame(const char *call, uint8_t ssid, uint8_t path, const char *name, uint32_t utc, int32_t lat, int32_t lon, char st, char sc, const char *comment, uint8_t *f);
uint32_t ub_aprs_object_frame_a(const char *call, uint8_t ssid, uint8_t path, const char *name, uint32_t utc, int32_t lat, int32_t lon, char st, char sc, const char *comment, uint8_t ambig, uint8_t *f);
uint32_t ub_aprs_telem_frame(const char *call, uint8_t ssid, uint8_t path, uint32_t seq, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint8_t bits, uint8_t *f);
uint32_t ub_aprs_telem_meta(const char *call, uint8_t ssid, uint8_t path, uint32_t kind, uint8_t *f);
uint8_t ub_prop_path(uint8_t base_path, uint32_t seq);
int ub_timeslot_ok(uint32_t utc, uint8_t slot);
#define UB_NFIXED 8u
extern const uint16_t ub_fixed_s[UB_NFIXED];                                 /* 30, 60, 120, 180, 300, 600, 900, 1800 s */
typedef struct { uint8_t range, down_s; uint16_t smooth10; } UbSpeedoScale;
uint32_t ub_speedo_max(uint8_t range, int imperial);                         /* 60/140/260 km/h or 40/90/160 mph */
void ub_speedo_tick(UbSpeedoScale *sc, uint32_t spd10, int imperial);        /* 1 Hz step: hysteresis + 30 s downscale hold + smoothing */
typedef struct { uint16_t w, h, flags, crc; } UbBootHdr;
int ub_boot_hdr(const uint8_t h[16], UbBootHdr *b);
void ub_boot_mkhdr(uint16_t w, uint16_t h, uint16_t flags, uint16_t crc, uint8_t out[16]);
int ub_boot_write_ok(uint32_t off, uint32_t n);
/* ---------------- v0.52.0: per-profile SmartBeacon tables, IARU regions & band limits ---------------- */
#define UB_NMINIV 4u
extern const uint16_t ub_min_iv_s[UB_NMINIV];                                /* 30, 60, 120, 180 s */
#define UB_NCKMH 11u
extern const uint8_t ub_ckmh[UB_NCKMH];                                      /* 3, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50 km/h */
#define UB_NCMINS 5u
extern const uint8_t ub_cmin_s[UB_NCMINS];                                   /* 8, 10, 15, 20, 30 s */
#define UB_NREG 3u
#define UB_BAND_GUARD 1000u                                                  /* 10 kHz guard margin inside band edges (10-Hz units) */
int ub_tx_band_ok(uint32_t f_10hz, uint32_t region);                         /* 1 = allowed TX freq in IARU region 0..2 */
int ub_qsy_band_ok(uint32_t f_10hz);                                         /* 1 = 144-148 or 420-450 MHz (region-independent) */
uint32_t ub_reg_nfreq(uint32_t region);                                      /* number of entries in region (incl. Custom) */
uint32_t ub_reg_freq(uint32_t region, uint32_t idx, uint32_t custom_f);      /* frequency in 10-Hz units */
int ub_reg_is_custom(uint32_t region, uint32_t idx);                         /* 1 = Custom entry */
uint32_t ub_reg_find_freq(uint32_t region, uint32_t f_10hz, int is_custom);  /* matching index in region, or 0 */
enum { UB_BS_LED = 37, UB_BS_GEOID_MODE, UB_BS_GEOID_OFF, UB_BS_BOOT_S, UB_BS_DIM_S, UB_BS_BCN_MODE, UB_BS_FIXED_IV,
       UB_BS_PROP_PATH, UB_BS_TIMESLOT, UB_BS_MICE_MSG, UB_BS_TELEM_IV, UB_BS_ZONE_BCN, UB_BS_SIDE1, UB_BS_SIDE2,
       UB_BS_QSY_ON, UB_BS_QSY_FREQ, UB_BS_QSY_TONE, UB_BS_QSY_OFF, UB_BS_STATUS_TXT, UB_BS_OBJ_NAME, UB_BS_ROT1, UB_BS_ROT2, UB_BS_ROT_N,
       UB_BS_CMINS, UB_BS_AMBIG, UB_BS_REGION, UB_BS_FREQR, UB_BS_SB_DEF };
#endif
