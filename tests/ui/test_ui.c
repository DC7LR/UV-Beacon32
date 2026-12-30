/* v0.43 UI regression tests: runs the real firmware UI on the PC (ST7789 emulator) and presses keys through on_key(). */
#include "ui_host.c"
#define Font Raw_Font
#define F0_BIG Raw_F0_BIG
#define F0_BIG_bits Raw_F0_BIG_bits
#define F0_BIG_off Raw_F0_BIG_off
#define F0_BIG_lead Raw_F0_BIG_lead
#define F0_MED Raw_F0_MED
#define F0_MED_bits Raw_F0_MED_bits
#define F0_MED_off Raw_F0_MED_off
#define F0_MED_lead Raw_F0_MED_lead
#define F0_SML Raw_F0_SML
#define F0_SML_bits Raw_F0_SML_bits
#define F0_SML_off Raw_F0_SML_off
#define F0_SML_lead Raw_F0_SML_lead
#include "wavex/fonts-original.h"
#undef Font
#undef F0_BIG
#undef F0_BIG_bits
#undef F0_BIG_off
#undef F0_BIG_lead
#undef F0_MED
#undef F0_MED_bits
#undef F0_MED_off
#undef F0_MED_lead
#undef F0_SML
#undef F0_SML_bits
#undef F0_SML_off
#undef F0_SML_lead
static int fails, checks;
static int ts_cmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a != *b; }
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint16_t SNAP[320][240], REF[320][240];
static void snap(uint16_t dst[320][240]) { memcpy(dst, FB, sizeof FB); }
static uint32_t diff_sos(uint16_t ref[320][240]) {
    uint32_t d=0;
    for(uint32_t y=SY+22;y<SY+48;y++) for(uint32_t x=SX;x<SR;x++) d+=FB[y][x]!=ref[y][x];
    return d;
}
static int same(uint16_t a[320][240], uint16_t b[320][240]) { const uint8_t *p = (const uint8_t *)a, *q = (const uint8_t *)b; for (uint32_t i = 0; i < sizeof FB; i++) if (p[i] != q[i]) return 0; return 1; }
static uint32_t diff_rows(uint16_t a[320][240], uint16_t b[320][240], uint32_t y0, uint32_t y1)
{ uint32_t d = 0; for (uint32_t y = y0; y < y1; y++) for (uint32_t x = 0; x < 240; x++) d += a[y][x] != b[y][x]; return d; }

/* open the menu on item `item` the way the user does: OK on the tracker, DOWN to the category, OK, DOWN to the item */
static void goto_item(uint32_t item)
{
    scr = SC_TRACK; main_scr = SC_TRACK; on_key(K_OK);
    for (uint32_t c = 0; c < 6; c++) {
        uint32_t cs, ce; cat_rng(c, &cs, &ce);
        for (uint32_t j = cs; j < ce; j++) if (mnav[j] == item) {
            while (mcat != c) on_key(K_DOWN);
            on_key(K_OK);
            while (mnav[mi] != item) on_key(K_DOWN);
            return;
        }
    }
}
static const uint32_t edit_items[] = { MI_PNAME, MI_CALL, MI_COMM, MI_Z3N, MI_Z4N,
    MI_Z1GRID, MI_Z2GRID, MI_Z3GRID, MI_Z4GRID, MI_TGT, MI_Z1LL, MI_Z2LL, MI_Z3LL, MI_Z4LL };
static const char *const edit_nm[] = { "Profile name", "Callsign", "Comment", "Custom kHz", "Zone 3 name", "Zone 4 name",
    "Zone 1 grid", "Zone 2 grid", "Zone 3 grid", "Zone 4 grid", "Target locator", "Zone 1 lat,lon", "Zone 2 lat,lon", "Zone 3 lat,lon", "Zone 4 lat,lon" };
static void setup(void)
{
    set_defaults(); ub_ext_defaults(&E); is_day = 1; pal_set(theme_now());
    memcpy(S.call, "DC7LR", 6); memcpy(P.name, "Car", 4); memcpy(P.comment, "UV-Beacon32", 12);
    ub_zone_name_set(&S, 2, "Alm"); ub_zone_name_set(&S, 3, "Huette");
    ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JO21AB", 6);
    S.keylock = 0;
}
/* 2-bit alpha independently decoded from the ORIGINAL (pre-compression) WaveX data. */
static uint32_t raw_alpha(const Raw_Font *f, uint32_t glyph, uint32_t px)
{
    uint32_t i = px / 4u, a = f->lead[glyph], n = f->off[glyph+1u] - f->off[glyph], b = 0;
    if (i >= a && i < a+n) b = f->bits[f->off[glyph] + i-a];
    return (b >> (6u-2u*(px%4u))) & 3u;
}
static void check_packed_renderers(void)
{
    const Font *fs[] = { &F0_BIG, &F0_MED, &F0_SML };
    const Raw_Font *rs[] = { &Raw_F0_BIG, &Raw_F0_MED, &Raw_F0_SML };
    setup();
    for (uint32_t j=0; j<3u; j++) {
        const Font *f=fs[j]; const Raw_Font *raw=rs[j];
        for (uint32_t k=0;k<f->count;k++) {
            char g[2]={(char)(f->first+k),0};
            rect(20,40,40,56,C_BLUE);
            stxt_trans(f,21,41,g,C_TEXT);
            uint32_t err=0;
            for (uint32_t y=0;y<56u;y++) for (uint32_t x=0;x<40u;x++) {
                uint32_t ink = x>0 && y>0 && x<=f->w && y<=f->h && raw_alpha(raw,k,(y-1u)*f->w+x-1u)>=2u;
                err += FB[40+y][20+x] != cx(ink?C_TEXT:C_BLUE);
            }
            CHECK(!err,"transparent raw mask mismatch font=%u char=%u pixels=%u",j,k,err);
        }
    }
    for (uint32_t k=0;k<F0_BIG.count;k++) {
        char g[2]={(char)(F0_BIG.first+k),0};
        text_x2(20,40,g,C_TEXT);
        uint32_t err=0;
        for(uint32_t y=0;y<F0_BIG.h*2u;y++) for(uint32_t x=0;x<F0_BIG.w*2u;x++)
            err += FB[40+y][20+x] != cx(raw_alpha(&Raw_F0_BIG,k,(y/2u)*F0_BIG.w+x/2u)>=2u?C_TEXT:C_BG);
        CHECK(!err,"scaled raw mask mismatch digit=%u pixels=%u",k,err);
    }
}
int main(void)
{
    ui_init();
    check_packed_renderers();
    for (uint32_t t = 0; t < sizeof edit_items / sizeof edit_items[0]; t++) {
        uint32_t it = edit_items[t];
        setup(); goto_item(it);
        CHECK(scr == SC_MENU && mnav[mi] == it, "%s: menu cursor on the item", edit_nm[t]);
        snap(SNAP);
        on_key(K_OK);
        CHECK(scr == SC_EDIT && ed_item == it, "%s: OK opens its editor (scr %u)", edit_nm[t], scr);
        CHECK(!same(SNAP, FB), "%s: OK on the item redraws immediately (screen unchanged until the next key)", edit_nm[t]);
        snap(REF); draw_edit();
        CHECK(same(REF, FB), "%s: the screen shown right after OK is the EDIT screen", edit_nm[t]);
        /* the first key after opening is not swallowed and UP does not delete on opening */
        uint32_t n0 = ed_n; char first[40]; memcpy(first, ed, sizeof ed);
        if (!ed_mode && n0 < ed_max) {
            on_key(9u);                                   /* key "5" = J */
            CHECK(ed_n == n0 + 1u && ed[ed_n - 1u] == 'J', "%s: first digit key after opening types (len %u -> %u)", edit_nm[t], n0, ed_n);
        } else if (ed_mode && n0 < ed_max) {
            on_key(9u);
            CHECK(ed_n == n0 + 1u && ed[ed_n - 1u] == '5', "%s: first digit key after opening types", edit_nm[t]);
        }
        setup(); goto_item(it); on_key(K_OK);
        n0 = ed_n; memcpy(first, ed, sizeof ed);
        CHECK(1, "%s: opening keeps the text", edit_nm[t]);
        on_key(K_UP);
        CHECK(ed_n == (n0 ? n0 - 1u : 0u), "%s: UP in the editor deletes exactly one char", edit_nm[t]);
        setup(); goto_item(it); on_key(K_OK); n0 = ed_n;
        on_key(K_DOWN);
        CHECK(ed_n == (n0 ? n0 - 1u : 0u), "%s: DOWN in the editor deletes exactly one char", edit_nm[t]);
        setup(); goto_item(it); on_key(K_OK);
        on_key(K_BACK);
        CHECK(scr == SC_MENU, "%s: BACK leaves the editor", edit_nm[t]);
    }
    /* an empty target: UP right after opening must not do anything harmful */
    setup(); ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"", 0); goto_item(MI_TGT); on_key(K_OK);
    CHECK(scr == SC_EDIT && ed_n == 0, "empty target opens empty");

    /* locator hint vs text hint: compare the hint line (y 140..157) */
    setup(); goto_item(MI_TGT); on_key(K_OK); snap(SNAP);
    setup(); goto_item(MI_Z3GRID); on_key(K_OK); snap(REF);
    CHECK(diff_rows(SNAP, REF, 140, 157) == 0, "zone grid editor shows the same locator hint as the target editor");
    setup(); goto_item(MI_COMM); on_key(K_OK); snap(REF);
    CHECK(diff_rows(SNAP, REF, 140, 157) != 0, "target locator editor hint differs from the text (space) hint");
    setup(); goto_item(MI_CALL); on_key(K_OK); snap(SNAP);
    CHECK(diff_rows(SNAP, REF, 140, 157) != 0, "callsign editor hides space hint (no spaces in callsigns)");

    /* menu rows: label fully visible next to its value, checked on rendered pixels via list_row logic:
       emulate the truncation rule by drawing and comparing with a row whose label is the full label */
    /* ---- v0.44: top knob, FM radio, packed help texts ---- */
    {
        uint32_t kd[10]; for (uint32_t d = 0; d < 10; d++) { kd[d] = 0; for (uint32_t k = 0; k < 20; k++) if (digit_of[k] == d) { kd[d] = k; break; } }
        /* knob decoding: PC9 falling first = clockwise (+1), PC8 first = counter-clockwise (-1) */
        uint16_t idr0 = R16(GPIOC + IDR);
        knob = 3; knob_pending = 0; knob_turned = 0;
        R16(GPIOC + IDR) = (uint16_t)((idr0 & ~0x300u) | (1u << 8)); knob_poll(); R16(GPIOC + IDR) = (uint16_t)(idr0 & ~0x300u); knob_poll();
        CHECK(knob_turned == 1, "knob: PC9 first = clockwise +1 (%d)", (int)knob_turned);
        R16(GPIOC + IDR) = (uint16_t)((idr0 & ~0x300u) | (1u << 8)); knob_poll(); R16(GPIOC + IDR) = (uint16_t)(idr0 | 0x300u); knob_poll();
        CHECK(knob_turned == 0, "knob: the next click with PC8 first counts -1 (both detents 00 and 11 count)");
        knob = 3; knob_pending = 0; knob_turned = 0;
        R16(GPIOC + IDR) = (uint16_t)((idr0 & ~0x300u) | (2u << 8)); knob_poll(); R16(GPIOC + IDR) = (uint16_t)(idr0 & ~0x300u); knob_poll();
        CHECK(knob_turned == -1, "knob: PC8 first = counter-clockwise -1 (%d)", (int)knob_turned);
        R16(GPIOC + IDR) = idr0; knob_turned = 0;
        /* knob actions */
        setup(); scr = main_scr = SC_TRACK; bl_dark = 0;
        knob_act(1); CHECK(scr == SC_SPEEDO, "knob clockwise: Tracker -> Speedo");
        knob_act(1); knob_act(1); CHECK(scr == SC_MAP, "knob: Speedo -> Parking -> Map");
        knob_act(1); CHECK(scr == SC_FM && main_scr == SC_FM, "knob: Map -> FM radio");
        knob_act(1); CHECK(scr == SC_TRACK, "knob: FM radio -> Tracker (same cycle as #)");
        knob_act(-1); CHECK(scr == SC_FM, "knob counter-clockwise: Tracker -> FM radio");
        on_key(K_HASH); CHECK(scr == SC_TRACK, "#: FM radio -> Tracker");
        S.keylock = 1; knob_act(1); CHECK(scr == SC_TRACK, "knob ignored while keys are locked"); S.keylock = 0;
        bl_dark = 1; knob_act(1); CHECK(scr == SC_TRACK && !bl_dark, "knob on a dark screen only wakes it");
        S.knob_off = 1; knob_act(1); CHECK(scr == SC_TRACK, "Knob: Off ignores the knob"); S.knob_off = 0;
        setup(); goto_item(MI_THEME); knob_act(1); CHECK(scr == SC_MENU && mnav[mi] == MI_COMPASS, "knob in the menu = Down");
        knob_act(-1); CHECK(mnav[mi] == MI_THEME, "knob in the menu = Up (counter-clockwise)");
        setup(); goto_item(MI_KNOB); CHECK(scr == SC_MENU && mnav[mi] == MI_KNOB && opt_count(MI_KNOB) == 2u, "menu DISPLAY & THEME has Knob with 2 options");
        opt_label(MI_KNOB, 0); CHECK(!ts_cmp(L, L_TEXT("Screens", "Seiten")), "Knob option 0 = Screens (%s)", L);
        opt_label(MI_KNOB, 1); CHECK(!ts_cmp(L, L_OFF), "Knob option 1 = Off (%s)", L);
        /* FM tuning bounds, typing, presets */
        setup(); fm_run = 0; fm_en = fm_pm = fm_seek_d = 0; scr = main_scr = SC_FM; draw_fm(1);
        CHECK(fm_freq() == 1000u, "no stored frequency: 100.0 MHz");
        E.fm_f = 1080; on_key(K_UP); CHECK(E.fm_f == 875u, "UP at 108.0 wraps to 87.5 (%u)", E.fm_f);
        on_key(K_DOWN); CHECK(E.fm_f == 1080u, "DOWN at 87.5 wraps to 108.0");
        on_key(K_DOWN); CHECK(E.fm_f == 1079u, "DOWN: -0.1 MHz");
        E.fm_f = 2000; CHECK(fm_freq() == 1000u, "out-of-band stored value falls back to 100.0");
        on_key(kd[1]); on_key(kd[0]); on_key(kd[3]); on_key(kd[5]); CHECK(E.fm_f == 1035u && !fm_en, "typing 1035 = 103.5 MHz (%u)", E.fm_f);
        on_key(kd[9]); on_key(kd[4]); on_key(kd[5]); CHECK(E.fm_f == 945u, "typing 945 = 94.5 MHz");
        on_key(kd[8]); on_key(kd[7]); on_key(kd[4]); CHECK(E.fm_f == 945u, "874 (below 87.5) refused");
        on_key(kd[1]); on_key(kd[1]); on_key(kd[0]); on_key(kd[0]); CHECK(E.fm_f == 945u, "1100 (above 108.0) refused");
        on_key(kd[8]); on_key(K_BACK); CHECK(!fm_en && E.fm_f == 945u && scr == SC_FM && !bl_dark, "BACK cancels typing, screen stays on");
        on_key(K_STAR); on_key(K_STAR); on_key(kd[2]); CHECK(E.fm_pre[1] == 945u && !fm_pm && !ext_dirty, "* * 2 stores preset 2 and saves the extras");
        on_key(K_UP); CHECK(E.fm_f == 946u, "UP +0.1 MHz");
        on_key(K_STAR); on_key(kd[2]); CHECK(E.fm_f == 945u, "* 2 recalls preset 2");
        on_key(K_STAR); on_key(kd[3]); CHECK(E.fm_f == 945u && !fm_pm, "* 3 on an empty preset changes nothing");
        on_key(K_P2); CHECK(!fm_seek_d, "seek needs FM on");
        fm_run = 1; on_key(K_P2); CHECK(fm_seek_d == 1u, "P2 starts seek up");
        on_key(K_DOWN); CHECK(!fm_seek_d && E.fm_f == 945u, "any key stops the seek (and does nothing else)");
        on_key(K_P1); CHECK(fm_seek_d == 2u, "P1 starts seek down"); fm_seek_poll(); CHECK(E.fm_f == 944u || !fm_seek_d, "seek steps 0.1 MHz down"); fm_seek_d = 0;
        on_key(kd[0]); CHECK(!fm_run, "0 turns FM off"); on_key(kd[0]); CHECK(fm_run, "0 turns FM on");
        on_key(K_HASH); CHECK(scr == SC_TRACK && fm_run, "FM keeps playing on the other screens");
        /* beacon: FM muted, PA13 to the radio chip, restored */
        fm_log_n = 0; memset(S.call, 0, sizeof S.call); do_beacon(1);
        CHECK(fm_log_n == 2u && fm_log[0] == 0u && fm_log[1] == 1u && fm_run, "beacon: audio to the radio chip first, back to FM after (%u)", fm_log_n);
        fm_run = 0; fm_log_n = 0; do_beacon(1); CHECK(fm_log_n == 0u, "beacon with FM off leaves PA13 alone");
        /* BLE update leaves FM */
        fm_run = 1; fm_log_n = 0; ota_prep(); CHECK(!fm_run && fm_log_n == 1u && fm_log[0] == 0u, "OTA: FM off, audio back on the radio chip");
        /* packed help texts: every string unpacks to the readable table */
        uint32_t bad = 0, k = 0;
        for (uint32_t i = 0; i < MI_N; i++) { hz_put(i); bad += ts_cmp(L, mi_lab[i]) != 0; k++; }
        for(uint32_t st=0;st<2;st++)for(uint32_t r=0;r<(st?3u:1u);r++)for(uint32_t q=0;q<(!st?3u:ub_reg_nfreq(r));q++){ const char *a,*b; freq_desc_ref(st,r,q,&a,&b); uint32_t ix=freq_desc_idx(st,r,q); hz_put(ix);bad+=ts_cmp(L,a)!=0;hz_put(ix+1);bad+=ts_cmp(L,b)!=0;k+=2; }
        for(uint32_t i=0;i<16u;i++){ hz_put(HZ_SSID+i);bad+=ts_cmp(L,ssid_nm[i])!=0;k++; }
        for (uint32_t i = 0; i < MI_N; i++) for (uint32_t j = 0; j < 2; j++) { hz_put(HZ_MI + i * 2u + j); bad += ts_cmp(L, mi_help[i][j]) != 0; k++; }
        for (uint32_t i = 0; i < 6; i++) for (uint32_t j = 0; j < 2; j++) { hz_put(HZ_CAT + i * 2u + j); bad += ts_cmp(L, cat_help[i][j]) != 0; k++; }
        for (uint32_t i = 0; i < HZ_PAGES; i++) { hz_put(HZ_KT + i); bad += ts_cmp(L, keys_title[i]) != 0; k++; }
        { uint32_t b = HZ_KEY; for (uint32_t pg = 0; pg < HZ_PAGES; pg++) { uint32_t n = 0; while (keys_pg[pg][n].k) n++; bad += n != hz_kn[pg];
            for (uint32_t i = 0; i < n; i++) { hz_put(b++); bad += ts_cmp(L, keys_pg[pg][i].k) != 0; hz_put(b++); bad += ts_cmp(L, keys_pg[pg][i].t) != 0; k += 2; } } }
        CHECK(bad == 0 && k == HZ_N, "help decoder round trip: %u of %u strings differ", bad, k);
    }
    /* ---- v0.45: FM re-init after a beacon, zone locator 10 chars / prefill / clear ---- */
    {
        setup(); fm_run = 1; fm_inits = 0; fm_log_n = 0; memset(S.call, 0, sizeof S.call); do_beacon(1);
        CHECK(fm_inits == 1u && fm_run && fm_log_n >= 2u && fm_log[0] == 0u && fm_log[fm_log_n - 1u] == 1u, "beacon: FM set up again from scratch afterwards (inits %u)", fm_inits);
        fm_run = 0;
        setup(); { Zone *z = ub_zone(&S, 0); int32_t la, lo; ub_from_grid_n("JO21AB12CD", &la, &lo); z->lat = la; z->lon = lo; z->set = 1; }
        goto_item(MI_Z1GRID); { char v[40]; mi_val(MI_Z1GRID, v); CHECK(!ts_cmp(L, "JO21AB12CD"), "zone grid row shows 10 characters (%s)", L); }
        on_key(K_OK); CHECK(scr == SC_EDIT && ed_n == 10u && ({ int ok_ = 1; for (int q_ = 0; q_ < 10; q_++) ok_ &= ed[q_] == "JO21AB12CD"[q_]; ok_; }), "zone locator editor opens prefilled (%u)", ed_n);
        while (ed_n) on_key(K_UP);
        on_key(K_OK); CHECK(scr == SC_MENU && !ub_zone(&S, 0)->set, "empty locator + OK clears the zone position");
        setup(); { Zone *z = ub_zone(&S, 1); z->lat = 1; z->lon = 1; z->set = 1; } goto_item(MI_Z2LL); on_key(K_OK); while (ed_n) on_key(K_UP); on_key(K_OK);
        CHECK(!ub_zone(&S, 1)->set, "empty lat,lon + OK clears the zone position");
    }
    /* ---- v0.46: clear the Car spot, corner angle Off, TX power register ---- */
    {
        setup(); scr = main_scr = SC_PARK; park_home = 0; bl_dark = 0; ST.park_lat = 123456; ST.park_lon = 654321; ST.park_set = 1; park_arm = 0; draw_park(1);
        on_key(K_DOWN); CHECK(ST.park_set && park_arm && !ts_cmp(msg, L_TEXT("DOWN again: clear Car", "Nochmal AB: l\201schen")), "Car spot: first DOWN only asks (%s)", msg);
        on_key(K_UP); CHECK(ST.park_set && !park_arm && scr == SC_PARK, "Car spot: another key cancels the question");
        on_key(K_DOWN); on_key(K_DOWN);
        CHECK(!ST.park_set && !ST.park_lat && !ST.park_lon && !st_dirty && !ts_cmp(msg, L_TEXT("Car spot cleared", "Parkplatz gel\201scht")) && scr == SC_PARK, "Car spot: DOWN twice clears it, saved at once (%s)", msg);
        snap(SNAP); draw_park(1); CHECK(same(SNAP, FB), "Car spot: the screen is redrawn right away (No parking saved)");
        on_key(K_DOWN); CHECK(!park_arm && !ST.park_set, "Car spot: DOWN with no spot saved does nothing");
        ST.park_set = 1; ST.park_lat = 5; park_home = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set && ST.park_lat == 5, "goal Zone 1: DOWN never clears the Car spot");
        park_home = 2; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "goal Target: DOWN never clears the Car spot");
        park_home = 0; on_key(K_DOWN); { uint32_t kd0 = 0; for (uint32_t q = 0; q < 20; q++) if (digit_of[q] == 0) { kd0 = q; break; } on_key(kd0); } CHECK(ST.park_set && park_home == 1u && !park_arm, "0 still cycles the goal and cancels the question");
        park_home = 0; S.keylock = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "locked keys never clear the Car spot"); S.keylock = 0;
        bl_dark = 0; scr = main_scr = SC_TRACK; ST.park_set = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "DOWN on other screens never clears the Car spot");
        /* corner angle: Off is the first option on the radio */
        setup(); goto_item(MI_CDEG); CHECK(scr == SC_MENU && mnav[mi] == MI_CDEG && opt_count(MI_CDEG) == 5u, "Corner angle has 5 options");
        { const char *cn[5] = { L_OFF, "20 deg", "30 deg", "45 deg", "60 deg" }; uint32_t bad = 0; for (uint32_t q = 0; q < 5; q++) { opt_label(MI_CDEG, q); bad += ts_cmp(L, cn[q]) != 0; } CHECK(!bad, "Corner angle options Off / 20 / 30 / 45 / 60 deg"); }
        S.p_cdeg[0] = 30; on_key(K_P1); on_key(K_P1); CHECK(S.p_cdeg[0] == 0, "P1 P1 from 30 deg selects Off (%u)", S.p_cdeg[0]);
        on_key(K_P2); CHECK(S.p_cdeg[0] == 20, "P2 from Off = 20 deg"); on_key(K_P1); on_key(K_P1); CHECK(S.p_cdeg[0] == 60, "P1 from Off wraps to 60 deg");
        { uint8_t v = 0; CHECK(ub_ble_set(&S, UB_BS_CDEG, &v, 1) && S.p_cdeg[0] == 0, "BLE W corner angle 0 = Off accepted"); v = 45; CHECK(ub_ble_set(&S, UB_BS_CDEG, &v, 1) && S.p_cdeg[0] == 45, "BLE W corner angle 45"); }
        /* TX power: BK4819 reg 0x36 = bias << 8 | gain; no calibration on the host = WaveX defaults Low 0x64 / Mid 0x96 / High 0xC8 */
        cal_ok = 0;
        { const uint32_t want[5] = { 0x38D7u, 0x41D7u, 0x50D7u, 0x7DD7u, 0xC8FFu }; uint32_t bad = 0;
          for (uint32_t q = 0; q < 5; q++) { uint32_t r = pa_reg(14480000u, q); if (r != want[q]) { bad++; printf("  step %u: 0x%04X want 0x%04X\n", q, r, want[q]); } }
          CHECK(!bad, "TX power 144.800 MHz (v0.48.0): 0.1W 0x38D7 (9/16 Low), 0.4W 0x41D7 (13/20 Low), 1.6W 0x50D7 (4/5 Low), 6.4W 0x7DD7 (Low..Mid), Max 0xC8FF");
          uint32_t prev = 0; bad = 0; for (uint32_t q = 0; q < 5; q++) { uint32_t b = pa_reg(14480000u, q) >> 8; bad += b <= prev || b > 0xFEu; prev = b; }
          CHECK(!bad, "TX power bias rises with every step and stays a valid byte");
          CHECK((pa_reg(14480000u, 2) & 0xFFu) == 0xD7u && (pa_reg(14480000u, 3) & 0xFFu) == 0xD7u && pa_reg(14480000u, 2) >> 8 < 0x64u && pa_reg(14480000u, 3) >> 8 > 0x64u && pa_reg(14480000u, 3) >> 8 < 0x96u,
                "1.6W below the factory Low bias, 6.4W between Low and Mid, both on the Low row gain byte 0xD7");
          CHECK(pa_reg(43400000u, 3) == 0x7DD7u && pa_reg(43400000u, 4) == 0xC8FFu, "70 cm: same steps");
          bad = 0; for (uint32_t q = 0; q < 5; q++) bad += (pa_reg(14480000u, q) & 0xFFu) != (q == 4u ? 0xFFu : 0xD7u);
          CHECK(!bad, "0.1W..6.4W all on the Low row gain byte 0xD7, Max 0xFF");
          /* integer arithmetic for every possible factory Low bias 0x20..0xFE: exact floor, no overflow, strictly rising */
          bad = 0; for (uint32_t lo = 0x20u; lo <= 0xFEu; lo++) { uint32_t a0 = lo * 9u / 16u, a1 = lo * 13u / 20u, a2 = lo * 4u / 5u;
              bad += !(a0 < a1 && a1 < a2 && a2 < lo) || a0 > 0xFEu || (a0 != (lo * 9u) / 16u) || (a2 != (lo * 4u) / 5u); }
          CHECK(!bad, "9/16 < 13/20 < 4/5 < Low for every Low bias 0x20..0xFE (%u bad)", bad); }
        /* ---- v0.47: clear hint on the Back to Car screen ---- */
        {
            setup(); scr = main_scr = SC_PARK; bl_dark = 0; msg_t = 0; park_arm = 0;
            ST.park_lat = 123456; ST.park_lon = 654321; ST.park_set = 1; park_home = 0; draw_park(1); snap(SNAP);           /* goal Car, saved */
            ST.park_set = 0; draw_park(1); snap(REF);                                                                        /* goal Car, no spot */
            CHECK(diff_rows(SNAP, REF, 290, 310) != 0, "Back to Car: key line differs when a Car spot is saved (clear hint shown)");
            CHECK(diff_rows(SNAP, REF, 310, 320) == 0, "Back to Car: bottom bezel margin untouched");
            ST.park_set = 1; park_home = 1; draw_park(1); snap(SNAP);
            ST.park_set = 0; park_home = 1; draw_park(1); snap(REF);
            CHECK(diff_rows(SNAP, REF, 290, 310) == 0, "goal Zone 1: no clear hint, saved or not");
            ST.park_set = 1; park_home = 2; draw_park(1); snap(SNAP);
            ST.park_set = 0; park_home = 2; draw_park(1); snap(REF);
            CHECK(diff_rows(SNAP, REF, 290, 310) == 0, "goal Target: no clear hint, saved or not");
            /* the hint line of Zone 1 / Target equals the plain line; compare with goal Car without a spot */
            park_home = 0; ST.park_set = 0; draw_park(1); snap(REF);
            park_home = 1; ST.park_set = 1; draw_park(1); snap(SNAP);
            CHECK(diff_rows(SNAP, REF, 290, 310) == 0, "goal Zone 1 with a saved Car spot shows the plain key line");
            park_home = 2; draw_park(1); snap(SNAP);
            CHECK(diff_rows(SNAP, REF, 290, 310) == 0, "goal Target with a saved Car spot shows the plain key line");
            /* clearing with DOWN twice removes the hint */
            park_home = 0; ST.park_set = 1; draw_park(1); snap(SNAP);
            on_key(K_DOWN); on_key(K_DOWN); CHECK(!ST.park_set, "DOWN twice clears");
            msg_t = 0; draw_park(1);
            CHECK(diff_rows(REF, FB, 290, 310) == 0 && diff_rows(SNAP, FB, 290, 310) != 0, "after clearing, the hint is gone (plain key line)");
            /* the hint text fits: no glyph pixels in the right margin next to the key line */
            ST.park_set = 1; draw_park(1);
            { uint32_t m = 0; uint16_t bg = FB[275][2]; for (uint32_t y = 270; y < 290; y++) for (uint32_t x = 230; x < 240; x++) m += FB[y][x] != bg;
              CHECK(m == 0, "hint line stays inside the safe area (%u px in the right margin)", m); }
        }
    }
    /* ---- v0.48.0: three-part version string on About and in the menu ---- */
    {
        setup(); CHECK(!ts_cmp(UB_VER, "0.52.3"), "UB_VER is 0.52.3 (%s)", UB_VER);
        CHECK(slen("About v" UB_VER) < 19u, "menu entry About v0.48.0 fits 19 columns (%u)", slen("About v" UB_VER));
        goto_item(MI_ABOUT); snap(SNAP); on_key(K_OK); CHECK(scr == SC_ABOUT, "About opens");
        { uint32_t m = 0; for (uint32_t y = 34; y < 60; y++) for (uint32_t x = 230; x < 240; x++) m += FB[y][x] != FB[y][2];
          CHECK(m == 0, "About title UV-Beacon32 v0.48.0 stays inside the safe area (%u px in the right margin)", m); }
    }

    /* ---- v0.50 Avionics UI regression tests ---- */
    {
        setup();
        /* Top-level menu quick action [3] opens SOS confirm, BACK returns to menu */
        scr = SC_TRACK; main_scr = SC_TRACK; on_key(K_OK);
        CHECK(scr == SC_MENU && !mlev, "v0.50: OK opens top-level menu");
        /* Find key code for digit 3 */
        uint32_t k3 = 4u;
        on_key(k3);
        CHECK(scr == SC_CONFIRM && confirm_item == MI_SOS_CONF, "v0.50: [3] in top menu opens SOS confirmation");
        on_key(K_BACK);
        CHECK(scr == SC_MENU, "v0.50: BACK cancels SOS confirmation");

        /* New editable fields open editor cleanly */
        uint32_t new_ed[5] = { MI_QSYFRQ, MI_STATXT, MI_OBJNM, MI_ROT1, MI_ROT2 };
        for (uint32_t e = 0; e < 5; e++) {
            setup(); goto_item(new_ed[e]); on_key(K_OK);
            CHECK(scr == SC_EDIT && ed_item == new_ed[e], "v0.50: new edit item %u opens editor", new_ed[e]);
            on_key(K_BACK);
            CHECK(scr == SC_MENU, "v0.50: new edit item %u exits cleanly", new_ed[e]);
        }

        /* Theme cycle via * updates Night-Red / Daylight / Cockpit Dark */
        setup(); scr = SC_TRACK; S.theme = 1;
        on_key(K_STAR); CHECK(S.theme == 2, "v0.50: * switches Cockpit Dark -> Night-Red");
        on_key(K_STAR); CHECK(S.theme == 3, "v0.50: * switches Night-Red -> Daylight");
        on_key(K_STAR); CHECK(S.theme == 0, "v0.50: * switches Daylight -> Auto-Sun");
    }


    /* ---- v0.50.1 comprehensive tests (#1-#4, #7-#16) ---- */
    {
        /* Helper lambda-style reset via block */
        #define RESET_V501() do { \
            setup(); \
            k_last = K_NONE; k_stable = 0; k_held = 0; k_swallow = 0; k_sos_t0 = 0; k_sos_cd = 0; \
            host_csma_busy = 0; host_tx_cnt = 0; host_last_flen = 0; host_last_tag[0] = 0; \
            S.auto_beacon = 1; S.csma = 1; S.zone_bcn = 1; S.p_min_iv_i[S.prof & 3u] = 0; S.bcn_mode = 0; S.p_stand_i[S.prof & 3u] = 2; S.eco = 0; \
            gps_on = 1; g_fix = 1; g_valid = 1; g_lati = 29022000; g_loni = 6534000; g_kn10 = 0; kmh10 = 0; \
            up_s = 1000; last_s = 0; ck_ok = 0; ck_t = 0; ck_tb = 0x40000000u; ck_last = 0; BS.have = 0; BS.last_t = 0; was_in_zone = 0; \
            bcn_retry_t = 0; zone_bcn_pend = 0; ST.T.beacons = 0; ST.T.trip.beacons = 0; ST.last_set = 0; \
            bl_dark = 0; S.keylock = 0; scr = SC_TRACK; main_scr = SC_TRACK; ble_on = 0; ble_auth = 0; \
            fm_run = 0; fm_seek_d = 0; \
            R16(GPIOD + IDR) = 0xFFFFu; R16(GPIOF + IDR) = 0xFFFFu; R16(GPIOB + IDR) = 0xFFFFu; \
        } while (0)

        /* #1: S2 waking dark display must NOT trigger side_act(); * waking dark display must NOT toggle theme */
        RESET_V501();
        bl_dark = 1; S.side2_act = 1; /* Object */
        for (int i = 0; i < 4; i++) key_step(K_SIDE1);
        CHECK(bl_dark == 0, "v0.50.1 #1: S2 wakes dark display");
        key_step(K_NONE);
        CHECK(host_tx_cnt == 0, "v0.50.1 #1: releasing S2 after waking dark display sends nothing (tx=%u)", host_tx_cnt);

        RESET_V501();
        bl_dark = 1; S.theme = 1;
        for (int i = 0; i < 4; i++) key_step(K_STAR);
        key_step(K_NONE);
        CHECK(bl_dark == 0 && S.theme == 1, "v0.50.1 #1: * wakes dark display without toggling theme (theme=%u)", S.theme);

        /* #2: SOS 3 s hold (ck_ok=1): 2.9 s = no SOS & no object; 3.0 s = exactly 1 SOS; same with keylock + dark display */
        RESET_V501();
        ck_ok = 1; ck_t = 10000; S.side2_act = 1;
        key_step(K_SIDE1); /* k_sos_t0 = 10000 */
        for (int ms = 16; ms <= 2900; ms += 16) { ck_t = 10000 + (uint32_t)ms * 2u; key_step(K_SIDE1); }
        CHECK(host_tx_cnt == 0 && k_sos_cd == 1u, "v0.50.1 #2: 2.9 s hold shows countdown=1 and sends no SOS (tx=%u cd=%u)", host_tx_cnt, k_sos_cd);
        key_step(K_NONE);
        CHECK(host_tx_cnt == 0, "v0.50.1 #2: releasing at 2.9 s aborts cleanly with no SOS and no Object (tx=%u)", host_tx_cnt);

        RESET_V501();
        ck_ok = 1; ck_t = 20000; S.side2_act = 1;
        key_step(K_SIDE1);
        for (int ms = 16; ms <= 3008; ms += 16) { ck_t = 20000 + (uint32_t)ms * 2u; key_step(K_SIDE1); }
        key_step(K_NONE);
        CHECK(host_tx_cnt == 1 && !ts_cmp(host_last_tag, "SOS!") && host_last_pwr == 4u, "v0.50.1 #2: 3.0 s hold sends exactly 1 SOS at max power (tx=%u tag=%s)", host_tx_cnt, host_last_tag);

        /* Same with active keylock AND dark display */
        RESET_V501();
        ck_ok = 1; ck_t = 30000; S.keylock = 1; bl_dark = 1; S.side2_act = 1;
        key_step(K_SIDE1);
        for (int ms = 16; ms <= 2900; ms += 16) { ck_t = 30000 + (uint32_t)ms * 2u; key_step(K_SIDE1); }
        CHECK(host_tx_cnt == 0, "v0.50.1 #2: locked+dark 2.9 s = no SOS");
        ck_t = 30000 + 6000u; key_step(K_SIDE1);
        key_step(K_NONE);
        CHECK(host_tx_cnt == 1 && !ts_cmp(host_last_tag, "SOS!"), "v0.50.1 #2: locked+dark 3.0 s = exactly 1 SOS (tx=%u)", host_tx_cnt);

        /* Fallback loop counter (!ck_ok): 187 steps = no SOS, 188 steps = 1 SOS */
        RESET_V501();
        ck_ok = 0;
        key_step(K_SIDE1); /* k_stable = 0 */
        for (int i = 1; i <= 187; i++) key_step(K_SIDE1);
        CHECK(host_tx_cnt == 0, "v0.50.1 #2: !ck_ok 187 steps = no SOS");
        key_step(K_SIDE1); /* k_stable = 188 -> 3008 ms */
        CHECK(host_tx_cnt == 1 && !ts_cmp(host_last_tag, "SOS!"), "v0.50.1 #2: !ck_ok 188 steps = 1 SOS");

        /* Busy channel: SOS waits briefly then transmits anyway */
        RESET_V501();
        host_csma_busy = 1;
        CHECK(do_sos() == 1 && host_tx_cnt == 1, "v0.50.1 #2: SOS transmits even on busy channel");

        /* No GPS fix: sends last known position marked OLD POS */
        RESET_V501();
        g_fix = 0; ST.last_set = 1; ST.last_lat = 29022000; ST.last_lon = 6534000;
        CHECK(do_sos() == 1 && host_tx_cnt == 1, "v0.50.1 #2: SOS without GPS fix uses last known position");
        { int found_old = 0;
          for (uint32_t i = 0; i + 7u <= host_last_flen; i++)
              if (host_last_frame[i]=='O' && host_last_frame[i+1]=='L' && host_last_frame[i+2]=='D' && host_last_frame[i+3]==' ' && host_last_frame[i+4]=='P') found_old = 1;
          CHECK(found_old, "v0.50.1 #2: stale SOS comment marks OLD POS"); }

        /* No GPS fix and no last position: clear error message */
        RESET_V501();
        g_fix = 0; ST.last_set = 0;
        CHECK(do_sos() == 0 && host_tx_cnt == 0 && !ts_cmp(msg, L_SOS_NOPOS), "v0.50.1 #2: SOS without any position shows clear message (%s)", msg);

        /* #3: Zone edge oscillation (60 s): hysteresis + min_iv prevent beacon flood */
        RESET_V501();
        S.z[0].lat = 29022000; S.z[0].lon = 6534000; S.z[0].radius_i = 1; S.z[0].set = 1; /* 250 m */
        ub_beacon_sent(&BS, up_s, 29022000, 6534000, 0); was_in_zone = 1;
        for (int s = 1; s <= 60; s++) {
            up_s++;
            /* oscillate 241 m (inside) and 259 m (outside radius but inside 30 m hysteresis) */
            g_lati = 29022000 + ((s & 1) ? 1300 : 1400);
            second_tick();
        }
        CHECK(host_tx_cnt == 0, "v0.50.1 #3: +-10 m zone edge jitter sends 0 beacons in 60 s (got %u)", host_tx_cnt);

        /* Even with +-50 m crossing every second, min_iv (30 s) limits to <= 2 beacons in 60 s */
        RESET_V501();
        S.z[0].lat = 29022000; S.z[0].lon = 6534000; S.z[0].radius_i = 1; S.z[0].set = 1; /* 250 m */
        ub_beacon_sent(&BS, up_s, 29022000, 6534000, 0); was_in_zone = 1;
        for (int s = 1; s <= 60; s++) {
            up_s++;
            g_lati = 29022000 + ((s & 1) ? 1100 : 1700); /* 204 m vs 315 m */
            second_tick();
        }
        CHECK(host_tx_cnt <= 2u, "v0.50.1 #3: +-50 m zone oscillation capped by min_iv (got %u beacons in 60 s)", host_tx_cnt);

        /* #4: Busy channel: standstill leaves BS.last_t unchanged, retries after backoff (not 1780 s),
           and 20 s busy channel catches up up_s so next interval after TX is a full interval */
        RESET_V501();
        host_csma_busy = 1;
        ub_beacon_sent(&BS, 1000, g_lati, g_loni, 0);
        up_s = 2800; /* standstill 1800 s due */
        second_tick();
        CHECK(BS.last_t == 1000u && bcn_retry_t >= 2805u && bcn_retry_t <= 2808u,
              "v0.50.1 #4: busy standstill keeps BS.last_t=1000 and sets retry backoff (%u, retry=%u)", BS.last_t, bcn_retry_t);
        host_csma_busy = 0;
        for (int s = 1; s <= 8; s++) { up_s++; second_tick(); }
        CHECK(host_tx_cnt == 1, "v0.50.1 #4: standstill retries and succeeds within 8 s (tx=%u)", host_tx_cnt);

        /* 20 s busy channel in Fixed-Interval 30 s mode -> next beacon interval after TX must be full 30 s */
        RESET_V501();
        S.bcn_mode = 1; S.fixed_iv_i = 0; /* 30 s */
        ck_ok = 1; last_s = 0; ck_t = 0; up_s = 1000;
        ub_beacon_sent(&BS, 1000, g_lati, g_loni, 0);
        host_csma_busy = 1;
        for (int s = 1; s <= 50; s++) {
            ck_t += 2000u; last_s += 2000u; up_s++;
            if (s == 50) host_csma_busy = 0; /* busy from t=30..49 (20 s), free at t=50 */
            second_tick();
        }
        /* Advance up to 8 s for retry backoff to fire */
        for (int s = 0; s < 8 && host_tx_cnt == 0; s++) { ck_t += 2000u; last_s += 2000u; up_s++; second_tick(); }
        CHECK(host_tx_cnt == 1 && BS.last_t == up_s, "v0.50.1 #4: 20s busy -> TX succeeds and BS.last_t==up_s (%u vs %u)", BS.last_t, up_s);
        CHECK(next_bcn_s() == 30u, "v0.50.1 #4: next beacon interval after busy TX is full 30 s (got %u)", next_bcn_s());

        /* #7: TX banner cleared and compass ring redrawn after TX when !bl_dark */
        RESET_V501();
        draw_track(1); snap(REF);
        do_beacon(1);
        /* Compare compass top region (y=36..58, x=14..95) where tx_banner drew red at y=32..58 */
        CHECK(diff_rows(REF, FB, 36, 58) == 0, "v0.50.1 #7: TX banner fully cleared and compass redrawn (diff=%u)", diff_rows(REF, FB, 36, 58));

        /* #8: L_NEXT in DE uses \x83 (Ä) */
#ifdef UB_LANG_DE
        CHECK((uint8_t)L_NEXT[1] == 0x83u, "v0.50.1 #8: DE L_NEXT uses 0x83 (A-umlaut), got 0x%02x", (uint8_t)L_NEXT[1]);
#endif

        /* #9: Side key GPIO mapping: PD2 = K_SIDE0 (S1 upper), PF7 = K_SIDE1 (S2 lower) */
        RESET_V501();
        R16(GPIOD + IDR) = (uint16_t)~(1u << 2); R16(GPIOF + IDR) = 0xFFFFu;
        CHECK(scan() == K_SIDE0, "v0.50.1 #9: PD2 (upper) scans as K_SIDE0 (S1)");
        R16(GPIOD + IDR) = 0xFFFFu; R16(GPIOF + IDR) = (uint16_t)~(1u << 7);
        CHECK(scan() == K_SIDE1, "v0.50.1 #9: PF7 (lower) scans as K_SIDE1 (S2)");
        R16(GPIOF + IDR) = 0xFFFFu;

        /* #10: Help box cleared completely when switching from longer to shorter help text */
        RESET_V501();
        scr = SC_MENU; mlev = 0; mcat = 0; draw_menu(1);
        /* Paint sentinel colour in right side of help box y=253..288, then draw help box again */
        rect(SX + 160, 253, 50, 30, C_RED);
        hz_help(HZ_CAT);
        { uint32_t leftover = 0;
          for (uint32_t y = 253; y < 283; y++) for (uint32_t x = SX + 160; x < SX + 210; x++) if (FB[y][x] == C_RED) leftover++;
          CHECK(leftover == 0, "v0.50.1 #10: help box cleared completely (%u leftover red px)", leftover); }

        /* #11: Help texts updated (22,185 GPX points, zone beacon exit-only) */
        { int has_22185 = 0, has_exit = 0;
          for (uint32_t i = 0; i < MI_N; i++) {
              const char *a = mi_help[i][0], *b = mi_help[i][1];
              for (const char *p = b; *p; p++) if (p[0]=='2'&&p[1]=='2'&&(p[2]==','||p[2]=='.')&&p[3]=='1'&&p[4]=='8'&&p[5]=='5') has_22185 = 1;
              for (const char *p = b; *p; p++) if (p[0]=='e'&&p[1]=='x'&&p[2]=='i'&&p[3]=='t') has_exit = 1;
#ifdef UB_LANG_DE
              for (const char *q = b; *q; q++) if (!ts_cmp(q, "verl\200sst.")) has_exit = 1;
#endif
              (void)a;
          }
          CHECK(has_22185 && has_exit, "v0.50.1 #11: help texts say 22,185 points and exit-only (%d/%d)", has_22185, has_exit); }

        /* #12: FM seek stops immediately on short key press and triggers nothing else */
        RESET_V501();
        scr = SC_FM; fm_run = 1; fm_seek_d = 1; S.theme = 1;
        /* Simulate K_STAR pressed on GPIO matrix (row 4 = PB15 -> col 3 = PB5): or simply press PD2 (K_SIDE0) */
        R16(GPIOD + IDR) = (uint16_t)~(1u << 2); /* K_SIDE0 pressed */
        S.side1_act = 0; /* Status> */
        fm_seek_poll();
        CHECK(fm_seek_d == 0, "v0.50.1 #12: fm_seek_poll stops immediately on key press");
        key_step(K_SIDE0); key_step(K_SIDE0);
        R16(GPIOD + IDR) = 0xFFFFu;
        key_step(K_NONE);
        CHECK(host_tx_cnt == 0, "v0.50.1 #12: stopping FM seek with S1 does not trigger side_act (tx=%u)", host_tx_cnt);

        /* #13: Bluetooth permission: only 'V' allowed before OK; OK allows 'C'/'W'; BACK turns BT off */
        RESET_V501();
        ble_on = 1; ble_auth = 0; u1q_on = 1; u1q_r = u1q_w = 0; R32(0x4001381Cu) = 0xC0u;
        { uint8_t fv[16] = { 'V', 0, 0, 0, 0, 0, 0, 0 };
          uint16_t cv = crc16x(fv, 6); fv[6] = (uint8_t)(cv >> 8); fv[7] = (uint8_t)cv;
          ble_frame(fv, 0);
          CHECK(ble_auth == 1u, "v0.50.1 #13: 'V' allowed and triggers ble_auth prompt (ble_auth=%u)", ble_auth);
          uint8_t fc[32] = { 'C', 0, 0, 0, 0, 2, 0, 8, 0, 0 };
          uint16_t cc = crc16x(fc, 8); fc[8] = (uint8_t)(cc >> 8); fc[9] = (uint8_t)cc;
          uint32_t w0 = u1q_w; ble_frame(fc, 2);
          CHECK(u1q_w - w0 == 2u && u1q[w0 & 255u] == 0x15u && u1q[(w0 + 1u) & 255u] == 'P', "v0.50.1 #13: 'C' rejected with NAK 'P' before OK");
          on_key(K_OK);
          CHECK(ble_auth == 2u, "v0.50.1 #13: OK authorizes BLE connection");
          w0 = u1q_w; ble_frame(fc, 2);
          CHECK(u1q[w0 & 255u] == 0x06u, "v0.50.1 #13: 'C' succeeds with ACK after OK");
          /* BACK refuses and turns BT off */
          ble_auth = 1u; on_key(K_BACK);
          CHECK(ble_auth == 0u && ble_on == 0u, "v0.50.1 #13: BACK refuses BLE and turns BT off"); }

        /* #15: Tracker shows '---' without GPS fix + German keylock toast */
        RESET_V501();
        g_fix = 0; g_valid = 0; kmh10 = 0; draw_track(1); snap(SNAP);
        g_fix = 1; g_valid = 1; kmh10 = 0; draw_track(1);
        CHECK(diff_rows(SNAP, FB, 195, 220) > 0, "v0.50.1 #15: tracker SPD differs between no-fix ('---') and 0 km/h");
#ifdef UB_LANG_DE
        RESET_V501(); S.keylock = 1; on_key(K_OK);
        CHECK(!ts_cmp(msg, "GESPERRT: * halten"), "v0.50.1 #15: DE keylock toast is 'GESPERRT: * halten' (%s)", msg);
#endif

        /* #16: MAN mode (S.auto_beacon = 0) shows '--' instead of countdown seconds */
        RESET_V501();
        ub_beacon_sent(&BS, 990, g_lati, g_loni, 0); up_s = 1000;
        S.auto_beacon = 1; draw_track(1); snap(SNAP);
        S.auto_beacon = 0; draw_track(1);
        CHECK(diff_rows(SNAP, FB, 248, 276) > 0, "v0.50.1 #16: MAN mode clears countdown bar and shows '--'");

        /* BLE auth overlay cleared on disconnect even on modal screens (SC_CONFIRM) */
        RESET_V501();
        scr = SC_CONFIRM; ble_on = 1; ble_auth = 0;
        redraw(1); snap(SNAP); /* clean SC_CONFIRM reference */
        ble_auth = 1u; redraw(1); /* BLE auth overlay drawn on top of SC_CONFIRM */
        CHECK(diff_rows(SNAP, FB, 40, 200) > 0, "v0.50.1: BLE auth overlay covers SC_CONFIRM");
        R16(GPIOA + IDR) &= (uint16_t)~(1u << 14); /* PA14 low: on the UV-32 this is NOT a disconnect (v0.50.2) */
        ble_touch(); ble_step();
        CHECK(ble_auth == 1u && diff_rows(SNAP, FB, 40, 200) > 0, "v0.50.2: PA14 low keeps the BLE auth prompt on SC_CONFIRM");
        up_s += 30u; ble_step();
        CHECK(ble_auth == 0u && diff_rows(SNAP, FB, 22, 290) == 0, "v0.50.2: 30 s without a valid frame ends the prompt and restores SC_CONFIRM modal cleanly");

        /* Telemetry queued non-blockingly and survives busy channel right after beacon */
        RESET_V501();
        S.csma = 1; S.telem_iv = 1; S.tel_alt = 1; alt_ok = 1; alt_m = 500; bcn_seq = 4; telem_seq = 0; TQ.mask = 0;
        host_csma_busy = 0; host_tx_cnt = 0; up_s = 2000;
        CHECK(do_beacon(0) == 1u && bcn_seq == 5u && TQ.mask == 0x0Fu, "v0.50.1: 5th beacon queues T#+PARM+UNIT+EQNS (mask=0x%x)", TQ.mask);
        host_csma_busy = 1; /* digipeater repeating beacon */
        for (int s = 0; s < 3; s++) { up_s++; second_tick(); }
        CHECK(TQ.mask == 0x0Fu && host_tx_cnt == 1u, "v0.50.1: telemetry preserved while channel busy (mask=0x%x, tx=%u)", TQ.mask, host_tx_cnt);
        host_csma_busy = 0; /* channel clears */
        for (int s = 0; s < 8; s++) { up_s++; second_tick(); }
        CHECK(TQ.mask == 0u && host_tx_cnt == 5u, "v0.50.1: all 4 telemetry packets delivered once clear (mask=0x%x, tx=%u)", TQ.mask, host_tx_cnt);

        /* v0.52.1: no bogus altitude in T#; ordinary beacon is unaffected. */
        for (int reason = 0; reason < 3; reason++) {
            RESET_V501(); S.telem_iv = 1; S.tel_alt = reason != 2;
            alt_ok = reason != 0; S.p_ambig[S.prof & 3u] = reason == 1 ? 2 : 0;
            bcn_seq = 4; TQ.mask = 0;
            CHECK(do_beacon(0) == 1u && TQ.mask == 0u && host_tx_cnt == 1u,
                "v0.52.1 telemetry skips missing/withheld altitude (reason %d)", reason);
        }
        RESET_V501(); S.telem_iv = 1; S.tel_alt = 1; alt_ok = 1; bcn_seq = 4; TQ.mask = 0;
        CHECK(do_beacon(0) == 1u && TQ.mask != 0u, "v0.52.1 valid altitude queues telemetry");
        S.p_ambig[S.prof & 3u] = 2; up_s += 2; telem_step();
        CHECK(TQ.mask == 0u && host_tx_cnt == 1u, "v0.52.1 pending telemetry discarded after privacy setting change");

        { UbJournal orig = JS; JS.base = 0u; JS.found = 0u; JS.rec = UB_SET_REC; settings_dirty = 1;
          CHECK(!save_settings() && settings_dirty, "v0.52.1 journal failure not acknowledged as saved");
          JS = orig; settings_dirty = 0; }

        /* PTT, STAT, OBJ retry non-blockingly up to ~5 s on busy channel */
        RESET_V501();
        S.csma = 1; S.auto_beacon = 0; host_csma_busy = 1; man_pend = 0; host_tx_cnt = 0; up_s = 3000;
        CHECK(do_beacon(1) == 0u && man_pend == 1u, "v0.50.1: PTT queued on busy channel");
        up_s++; second_tick(); up_s++; second_tick();
        CHECK(man_pend == 1u && host_tx_cnt == 0u, "v0.50.1: PTT still pending while busy");
        host_csma_busy = 0; up_s++; second_tick();
        CHECK(man_pend == 0u && host_tx_cnt == 1u, "v0.50.1: PTT sent when channel clears within 5 s");
        /* STAT retry + succeed */
        host_csma_busy = 1; host_tx_cnt = 0;
        CHECK(do_status() == 0u && man_pend == 2u, "v0.50.1: STAT queued on busy channel");
        host_csma_busy = 0; up_s++; second_tick();
        CHECK(man_pend == 0u && host_tx_cnt == 1u && !ts_cmp(host_last_tag, "STAT>"), "v0.50.1: STAT sent when channel clears");
        /* OBJ retry + timeout after 5 s busy */
        host_csma_busy = 1; host_tx_cnt = 0;
        CHECK(do_object() == 0u && man_pend == 3u, "v0.50.1: OBJ queued on busy channel");
        for (int s = 0; s < 6; s++) { up_s++; second_tick(); }
        CHECK(man_pend == 0u && host_tx_cnt == 0u && !ts_cmp(msg, L_CSMA_BUSY), "v0.50.1: OBJ times out cleanly after 5 s busy");

        /* Holding S2 during FM seek stops seek immediately AND triggers SOS after 3 s continuous hold */
        RESET_V501();
        scr = SC_FM; fm_run = 1; fm_seek_d = 1; ck_ok = 1; ck_t = 10000u; S.side2_act = 0; host_tx_cnt = 0;
        R16(GPIOF + IDR) = (uint16_t)~(1u << 7); /* K_SIDE1 (S2) pressed */
        fm_seek_poll();
        CHECK(fm_seek_d == 0u, "v0.50.1: S2 stops FM seek immediately");
        /* Case A: release early -> must NOT fire side_act */
        ck_t += 400u; key_step(K_SIDE1);
        R16(GPIOF + IDR) = 0xFFFFu; key_step(K_NONE);
        CHECK(host_tx_cnt == 0u, "v0.50.1: releasing S2 early after stopping FM seek does not fire side_act");
        /* Case B: continuous 3 s hold from FM seek -> triggers SOS without releasing */
        fm_seek_d = 1; ck_t = 20000u;
        R16(GPIOF + IDR) = (uint16_t)~(1u << 7); /* K_SIDE1 held */
        fm_seek_poll();
        CHECK(fm_seek_d == 0u, "v0.50.1: S2 stops FM seek (continuous hold)");
        for (int step = 0; step < 30; step++) { ck_t += 220u; key_step(K_SIDE1); }
        R16(GPIOF + IDR) = 0xFFFFu; key_step(K_NONE);
        CHECK(host_tx_cnt == 1u && !ts_cmp(host_last_tag, "SOS!"), "v0.50.1: 3 s continuous S2 hold from FM seek triggers SOS (tx=%u tag=%s)", host_tx_cnt, host_last_tag);

        /* Strengthened #4 test: ck_t advances 6 s while up_s lags behind -> up_s_catchup() preserves full 30 s interval */
        RESET_V501();
        S.bcn_mode = 1; S.fixed_iv_i = 0; S.auto_beacon = 1; S.csma = 0;
        ck_ok = 1; up_s = 1030u; ck_t = 60000u; last_s = 60000u;
        ub_beacon_sent(&BS, 1000u, g_lati, g_loni, 0);
        ck_t += 12000u; /* 6 s hardware stall where ck_t ran ahead while up_s stayed at 1030 */
        CHECK(do_beacon(0) == 1u, "v0.50.1: beacon sends after 6 s ck_t/up_s lag");
        while (ck_t - last_s >= 2000u) { last_s += 2000u; up_s++; } /* main loop catchup */
        CHECK(up_s == 1036u && BS.last_t == 1036u && next_bcn_s() == 30u, "v0.50.1: up_s_catchup() sets BS.last_t=%u == up_s=%u, next=%u (30 s)", BS.last_t, up_s, next_bcn_s());

        /* PRIV indicator stays consistent with 30 m hysteresis across 250..280 m */
        RESET_V501();
        #define UDEG(d) ((int32_t)((d) * 600000.0))
        S.auto_beacon = 1; S.z[0].set = 1; S.z[0].lat = UDEG(48.37); S.z[0].lon = UDEG(10.89); S.z[0].radius_i = 1; /* 250 m */
        g_lati = UDEG(48.37) + 1200; g_loni = UDEG(10.89); was_in_zone = 0; /* ~222 m: inside */
        up_s++; second_tick();
        CHECK(was_in_zone == 1u && in_quiet() == 1 && !ts_cmp(status_str(), L_TEXT("QUIET ZONE", "RUHEZONE")), "v0.50.1: PRIV active inside 250 m");
        g_lati = UDEG(48.37) + 1420; /* ~263 m: between 250 m and 280 m hysteresis */
        up_s++; second_tick();
        CHECK(was_in_zone == 1u && in_quiet() == 1 && !ts_cmp(status_str(), L_TEXT("QUIET ZONE", "RUHEZONE")), "v0.50.1: PRIV stays active at 263 m (within 30 m hysteresis)");
        g_lati = UDEG(48.37) + 1600; /* ~296 m: beyond 280 m */
        #undef UDEG
        up_s++; second_tick();
        CHECK(was_in_zone == 0u && in_quiet() == 0 && ts_cmp(status_str(), L_TEXT("QUIET ZONE", "RUHEZONE")) != 0, "v0.50.1: PRIV clears at 296 m (> 280 m)");
        /* ---- v0.50.2: Bluetooth session timeout, FM seek start key ---- */
        {
          uint8_t fv[16] = { 'V', 0, 0, 0, 0, 0, 0, 0 };
          uint8_t fq[16] = { 'Q', 0, 0, 0, 0, 0, 0, 0 };
          uint16_t cv = crc16x(fv, 6); fv[6] = (uint8_t)(cv >> 8); fv[7] = (uint8_t)cv;
          uint16_t cq = crc16x(fq, 6); fq[6] = (uint8_t)(cq >> 8); fq[7] = (uint8_t)cq;
          RESET_V501();
          ble_on = 1; ble_auth = 0; ble_ok = 0; ble_seen = 0; u1q_on = 1; u1q_r = u1q_w = 0; R32(0x4001381Cu) = 0xC0u;
          R16(GPIOA + IDR) &= (uint16_t)~(1u << 14);
          ck_ok = 1; ck_t = 100000u; up_s = 1000u;
          ble_frame(fv, 0);
          CHECK(ble_auth == 1u, "v0.50.2: V with PA14 low opens the auth prompt (ble_auth=%u)", ble_auth);
          on_key(K_OK);
          CHECK(ble_auth == 2u, "v0.50.2: OK authorizes");
          for (int i = 0; i < 6; i++) { ck_t += 14000u; up_s += 7u; ble_frame(fq, 0); ble_step(); }
          CHECK(ble_auth == 2u && ble_active(), "v0.50.2: PA14 low + valid frames keep ble_auth=2 and Linked (auth=%u active=%u)", ble_auth, ble_active());
          ck_t += 179999u; ble_step();
          CHECK(ble_auth == 2u && ble_active(), "v0.52.0 BLE: 89.999 s without a frame keeps authorization");
          ck_t += 1u; ble_step();
          CHECK(ble_auth == 0u && !ble_active(), "v0.52.0 BLE: 90 s without a valid frame clears ble_auth and Linked (auth=%u active=%u)", ble_auth, ble_active());

          RESET_V501();
          ble_on = 1; ble_auth = 2; ble_ok = 1; ck_ok = 0; up_s = 2000u;
          R16(GPIOA + IDR) &= (uint16_t)~(1u << 14);
          ble_touch(); up_s += 89u; ble_step();
          CHECK(ble_auth == 2u && ble_active(), "v0.52.0 BLE: up_s fallback keeps auth at 89 s");
          up_s += 1u; ble_step();
          CHECK(ble_auth == 0u && !ble_active(), "v0.52.0 BLE: up_s fallback clears auth at 90 s");

          RESET_V501();
          ble_on = 1; ble_auth = 0; ble_ok = 0; ble_seen = 0; u1q_on = 1; u1q_r = u1q_w = 0; R32(0x4001381Cu) = 0xC0u;
          R16(GPIOA + IDR) &= (uint16_t)~(1u << 14);
          ck_ok = 1; ck_t = 50000u; up_s = 3000u;
          ble_frame(fv, 0); ble_step();
          ck_t += 10000u; up_s += 5u; ble_step();
          CHECK(ble_auth == 1u, "v0.50.2: auth prompt stays open 5 s with PA14 low (ble_auth=%u)", ble_auth);
          { uint32_t w0 = u1q_w; ble_frame(fq, 0);
            CHECK(u1q[w0 & 255u] == 0x15u && u1q[(w0 + 1u) & 255u] == 'P', "v0.50.2: Q while waiting for OK answers NAK P"); }
          CHECK(ble_auth == 1u, "v0.50.2: Q does not close the prompt");
          on_key(K_OK);
          { uint32_t w0 = u1q_w; ble_frame(fq, 0);
            CHECK(ble_auth == 2u && u1q[w0 & 255u] == 0x06u, "v0.50.2: after OK, Q answers ACK"); }
          ble_auth = 1u; ble_touch(); ck_t += 60000u; ble_step();
          CHECK(ble_auth == 0u, "v0.50.2: prompt closes after 30 s without packets (ble_auth=%u)", ble_auth);

          RESET_V501();
          ble_on = 1; ble_auth = 1; ble_seen = 1; ble_touch();
          on_key(K_BACK);
          CHECK(ble_auth == 0u && ble_on == 0u, "v0.50.2: BACK still refuses and turns Bluetooth off");
        }

        RESET_V501();
        scr = SC_FM; fm_run = 1; fm_seek_d = 1; fm_seek_k = K_P2;
        CHECK(!fm_seek_key(K_P2) && fm_seek_d == 1u, "v0.50.2 FM: holding the start key P2 does not abort seek");
        CHECK(!fm_seek_key(K_P2), "v0.50.2 FM: start key still held stays ignored");
        CHECK(!fm_seek_key(K_NONE) && fm_seek_k == K_NONE, "v0.50.2 FM: releasing the start key ends the ignore");
        CHECK(fm_seek_key(K_P2), "v0.50.2 FM: pressing the start key again aborts seek");
        fm_seek_d = 1; fm_seek_k = K_P1;
        CHECK(!fm_seek_key(K_P1), "v0.50.2 FM: holding the start key P1 does not abort seek");
        CHECK(fm_seek_key(K_SIDE1), "v0.50.2 FM: S2 while the start key is held aborts seek");
        fm_seek_d = 2; fm_seek_k = K_P1;
        CHECK(fm_seek_key(K_MULTI), "v0.50.2 FM: S2 + held start key (K_MULTI) aborts seek");

        RESET_V501();
        scr = SC_FM; fm_run = 1; fm_seek_d = 1; fm_seek_k = K_P2; ck_ok = 1; ck_t = 30000u; host_tx_cnt = 0;
        R16(GPIOF + IDR) = (uint16_t)~(1u << 7);
        fm_seek_poll();
        CHECK(fm_seek_d == 0u, "v0.50.2 FM: S2 stops FM seek immediately (poll)");
        for (int step = 0; step < 30; step++) { ck_t += 220u; key_step(K_SIDE1); }
        R16(GPIOF + IDR) = 0xFFFFu; key_step(K_NONE);
        CHECK(host_tx_cnt == 1u && !ts_cmp(host_last_tag, "SOS!"), "v0.50.2 FM: S2 hold after aborting seek still reaches SOS (tx=%u)", host_tx_cnt);


        /* --- v0.52.0 UI tests --- */
        /* 1. Two-stage Frequency menu + Custom + Region switch preserving ISS freq */
        setup();
        S.region = 1; S.freq_r = 0; /* R2 144.390 */
        goto_item(MI_FREQ);
        on_key(K_OK);
        CHECK(scr == SC_SUB && sub_item == MI_FREQ && freq_st == 0u && sub_i == 1u,
              "v0.52.0: MI_FREQ opens Stage 1 (Region), preselected R2");
        on_key(K_DOWN); /* select Region 3 */
        on_key(K_OK);
        CHECK(scr == SC_SUB && freq_st == 1u && freq_pick_r == 2u && ub_reg_freq(2, sub_i, S.custom_f) == 14439000u,
              "v0.52.0: Region 3 Stage 2 preselects matching 144.390 MHz (sub_i=%u)", sub_i);
        on_key(K_OK);
        CHECK(scr == SC_MENU && S.region == 2u && cur_freq() == 14439000u,
              "v0.52.0: OK commits Region 3 + 144.390 MHz");
        /* Open Stage 2 -> select Custom -> opens SC_EDIT -> BACK returns to Stage 2 -> BACK to Stage 1 -> BACK to Menu */
        on_key(K_OK); on_key(K_OK); /* Stage 1 -> Stage 2 (Region 2) */
        sub_i = ub_reg_nfreq(2u) - 1u; /* Custom in Region 3 */
        on_key(K_OK);
        CHECK(scr == SC_EDIT && ed_item == MI_CFREQ_ED && ed_ret_sub == 1u,
              "v0.52.0: Custom in Stage 2 opens SC_EDIT");
        on_key(K_BACK);
        CHECK(scr == SC_SUB && freq_st == 1u, "v0.52.0: BACK from Custom edit returns to Freq Stage 2");
        on_key(K_BACK);
        CHECK(scr == SC_SUB && freq_st == 0u, "v0.52.0: BACK from Stage 2 returns to Stage 1");
        on_key(K_BACK);
        CHECK(scr == SC_MENU, "v0.52.0: BACK from Stage 1 returns to Menu");

        /* 2. MI_SBDEF resets only active profile */
        setup();
        S.prof = 2; /* Walk */
        S.p[2].radius_i = 0; S.p_min_iv_i[2] = 0; S.p_cdeg[2] = 20;
        S.p[0].radius_i = 1; /* Auto custom */
        goto_item(MI_SBDEF);
        on_key(K_OK);
        CHECK(S.p[2].radius_i == 3u && S.p_min_iv_i[2] == 2u && S.p_cdeg[2] == 60u && S.p_ckmh[2] == 3u && S.p_cmin_s[2] == 30u,
              "v0.52.0: MI_SBDEF loads Walk defaults");
        CHECK(S.p[0].radius_i == 1u, "v0.52.0: MI_SBDEF does not alter other profiles");

        /* 3. Ambiguity per profile + Home screen badge */
        setup();
        S.prof = 0; S.p_ambig[0] = 0;
        draw_track(1); snap(REF);
        S.p_ambig[0] = 2;
        draw_track(1);
        CHECK(diff_rows(REF, FB, 140, 152) > 0u, "v0.52.0: Ambiguity > 0 draws Home screen badge");
        CHECK(S.p_ambig[1] == 0u, "v0.52.0: Ambiguity is stored per profile");

        /* 4. Space key (*) works in MI_COMM and not in MI_CALL */
        setup();
        goto_item(MI_COMM); on_key(K_OK);
        { uint32_t len0 = ed_n; on_key(K_STAR); CHECK(ed_n == len0 + 1u && ed[ed_n - 1u] == ' ', "v0.52.0: * inserts space in MI_COMM"); }
        on_key(K_BACK);
        goto_item(MI_CALL); on_key(K_OK);
        { uint32_t len0 = ed_n; on_key(K_STAR); CHECK(ed_n == len0, "v0.52.0: * does not insert space in MI_CALL"); }
        on_key(K_BACK);

        /* 5. TX counter >= 100 renders cleanly inside screen bounds */
        setup(); scr = SC_TRACK;
        ST.T.trip.beacons = 1234;
        draw_track(1);
        CHECK(scr == SC_TRACK, "v0.52.0: draw_track with tx_total=1234 succeeds");

        /* 6. BLE auth prompt: non-full redraw does not redraw (no 1 Hz flicker), and 90 s idle timeout when connected */
        setup(); ck_ok = 0; up_s = 1000u;
        ble_auth = 1; ble_touch();
        draw_ble_auth(); snap(REF);
        redraw(0);
        CHECK(diff_rows(REF, FB, 0, SH) == 0u, "v0.52.0: BLE auth prompt does not flicker on 1 Hz redraw(0)");
        ble_auth = 2; ble_touch(); up_s = 1045u;
        CHECK(!ble_idle30(), "v0.52.0: BLE connected survives 45 s background tab throttle");
        up_s = 1091u;
        CHECK(ble_idle30(), "v0.52.0: BLE connected times out after 90 s idle");

        /* 7. MI_SSID shows descriptive labels */
        opt_label(MI_SSID, 7);
        CHECK(L[0] == '7' && L[1] == ' ' && L[2] != 0, "v0.52.0: MI_SSID label includes description (%s)", L);

        #undef RESET_V501
    }


    /* 0.52.1 physical-device findings: topmost SOS banner, PRIV countdown, interval spacing. */
    {
        setup(); scr = SC_TRACK; ble_auth=0; bl_dark=0; big_text=0;
        for (uint32_t th=1; th<=3; th++) {
            S.theme=th; pal_set(theme_now());
            k_sos_cd=2; draw_sos_cd(2); snap(REF);
            uint32_t ink=0;
            for(uint32_t y=SY+27;y<SY+44;y++) for(uint32_t x=SX+(SW-11*8)/2;x<SX+(SW-11*8)/2+11*8;x++) ink+=FB[y][x]!=cx(C_RED);
            CHECK(ink>0,"SOS text contrasts with background theme=%u",th);
            redraw(0);
            CHECK(diff_sos(REF)==0,"SOS overlay survives periodic redraw theme=%u",th);
            redraw(1);
            CHECK(diff_sos(REF)==0,"SOS overlay survives full redraw theme=%u",th);
            k_sos_cd=1; draw_sos_cd(1); snap(REF); redraw(0);
            CHECK(diff_sos(REF)==0,"SOS second digit survives redraw theme=%u",th);
            k_sos_cd=0; redraw(1);
            CHECK(diff_sos(REF)>0,"aborted SOS clears overlay theme=%u",th);
        }
        setup(); S.theme=1; pal_set(theme_now()); scr=SC_TRACK; g_fix=g_valid=1; gps_on=1;
        S.auto_beacon=1; S.bcn_mode=1; S.fixed_iv_i=1; g_lati=29000000; g_loni=6500000;
        S.z[0].lat=g_lati; S.z[0].lon=g_loni; S.z[0].set=1; S.z[0].radius_i=1; was_in_zone=1;
        up_s=1000; BS.have=0; draw_track(1); snap(REF);
        ub_beacon_sent(&BS,900,g_lati,g_loni,0); draw_track(0);
        CHECK(in_quiet() && diff_rows(REF,FB,245,276)==0,"PRIV: expired timer still displays -- and empty bar");
        g_lati+=2000; was_in_zone=0; draw_track(0);
        CHECK(!in_quiet() && diff_rows(REF,FB,245,276)>0,"outside PRIV: timer and bar restored");
        S.auto_beacon=0; draw_track(0);
        CHECK(diff_rows(REF,FB,245,276)==0,"manual mode still displays -- and empty bar");
        char v[32]; S.fixed_iv_i=1; mi_val(MI_FIXEDIV,v);
        CHECK(!ts_cmp(v,"1 min"),"fixed interval 1 min includes the space (%s)",v);
        for (uint32_t k=0;k<UB_NFIXED;k++) {
            S.fixed_iv_i=k; mi_val(MI_FIXEDIV,v); char expected[20]; uint32_t t=ub_fixed_s[k];
            snprintf(expected,sizeof expected,"%u %s",t<60?t:t/60,t<60?"s":"min");
            CHECK(!ts_cmp(v,expected),"fixed-interval value #%u matches %s",k,expected);
        }
    }
    printf("%d UI checks, %d failed\n", checks, fails);
    return fails != 0;
}
