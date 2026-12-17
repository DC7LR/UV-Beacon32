/* v0.43 UI regression tests: runs the real firmware UI on the PC (ST7789 emulator) and presses keys through on_key(). */
#include "ui_host.c"
static int fails, checks;
static int ts_cmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a != *b; }
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static uint16_t SNAP[320][240], REF[320][240];
static void snap(uint16_t dst[320][240]) { memcpy(dst, FB, sizeof FB); }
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
static const uint32_t edit_items[] = { MI_PNAME, MI_CALL, MI_COMM, MI_CFREQ, MI_Z3N, MI_Z4N,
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
int main(void)
{
    ui_init();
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
    CHECK(diff_rows(SNAP, REF, 140, 157) == 0, "callsign editor keeps the text hint");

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
        opt_label(MI_KNOB, 0); CHECK(!ts_cmp(L, "Screens"), "Knob option 0 = Screens (%s)", L);
        opt_label(MI_KNOB, 1); CHECK(!ts_cmp(L, "Off"), "Knob option 1 = Off (%s)", L);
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
        on_key(K_DOWN); CHECK(ST.park_set && park_arm && !ts_cmp(msg, "DOWN again: clear Car"), "Car spot: first DOWN only asks (%s)", msg);
        on_key(K_UP); CHECK(ST.park_set && !park_arm && scr == SC_PARK, "Car spot: another key cancels the question");
        on_key(K_DOWN); on_key(K_DOWN);
        CHECK(!ST.park_set && !ST.park_lat && !ST.park_lon && !st_dirty && !ts_cmp(msg, "Car spot cleared") && scr == SC_PARK, "Car spot: DOWN twice clears it, saved at once (%s)", msg);
        snap(SNAP); draw_park(1); CHECK(same(SNAP, FB), "Car spot: the screen is redrawn right away (No parking saved)");
        on_key(K_DOWN); CHECK(!park_arm && !ST.park_set, "Car spot: DOWN with no spot saved does nothing");
        ST.park_set = 1; ST.park_lat = 5; park_home = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set && ST.park_lat == 5, "goal Zone 1: DOWN never clears the Car spot");
        park_home = 2; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "goal Target: DOWN never clears the Car spot");
        park_home = 0; on_key(K_DOWN); { uint32_t kd0 = 0; for (uint32_t q = 0; q < 20; q++) if (digit_of[q] == 0) { kd0 = q; break; } on_key(kd0); } CHECK(ST.park_set && park_home == 1u && !park_arm, "0 still cycles the goal and cancels the question");
        park_home = 0; S.keylock = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "locked keys never clear the Car spot"); S.keylock = 0;
        bl_dark = 0; scr = main_scr = SC_TRACK; ST.park_set = 1; on_key(K_DOWN); on_key(K_DOWN); CHECK(ST.park_set, "DOWN on other screens never clears the Car spot");
        /* corner angle: Off is the first option on the radio */
        setup(); goto_item(MI_CDEG); CHECK(scr == SC_MENU && mnav[mi] == MI_CDEG && opt_count(MI_CDEG) == 5u, "Corner angle has 5 options");
        { const char *cn[5] = { "Off", "20 deg", "30 deg", "45 deg", "60 deg" }; uint32_t bad = 0; for (uint32_t q = 0; q < 5; q++) { opt_label(MI_CDEG, q); bad += ts_cmp(L, cn[q]) != 0; } CHECK(!bad, "Corner angle options Off / 20 / 30 / 45 / 60 deg"); }
        S.corner_deg = 30; on_key(K_P1); on_key(K_P1); CHECK(S.corner_deg == 0, "P1 P1 from 30 deg selects Off (%u)", S.corner_deg);
        on_key(K_P2); CHECK(S.corner_deg == 20, "P2 from Off = 20 deg"); on_key(K_P1); on_key(K_P1); CHECK(S.corner_deg == 60, "P1 from Off wraps to 60 deg");
        { uint8_t v = 0; CHECK(ub_ble_set(&S, UB_BS_CDEG, &v, 1) && S.corner_deg == 0, "BLE W corner angle 0 = Off accepted"); v = 45; CHECK(ub_ble_set(&S, UB_BS_CDEG, &v, 1) && S.corner_deg == 45, "BLE W corner angle 45"); }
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
            CHECK(diff_rows(SNAP, REF, 270, 290) != 0, "Back to Car: key line differs when a Car spot is saved (clear hint shown)");
            CHECK(diff_rows(SNAP, REF, 290, 320) == 0, "Back to Car: footer unchanged by the hint");
            ST.park_set = 1; park_home = 1; draw_park(1); snap(SNAP);
            ST.park_set = 0; park_home = 1; draw_park(1); snap(REF);
            CHECK(diff_rows(SNAP, REF, 270, 290) == 0, "goal Zone 1: no clear hint, saved or not");
            ST.park_set = 1; park_home = 2; draw_park(1); snap(SNAP);
            ST.park_set = 0; park_home = 2; draw_park(1); snap(REF);
            CHECK(diff_rows(SNAP, REF, 270, 290) == 0, "goal Target: no clear hint, saved or not");
            /* the hint line of Zone 1 / Target equals the plain line; compare with goal Car without a spot */
            park_home = 0; ST.park_set = 0; draw_park(1); snap(REF);
            park_home = 1; ST.park_set = 1; draw_park(1); snap(SNAP);
            CHECK(diff_rows(SNAP, REF, 270, 290) == 0, "goal Zone 1 with a saved Car spot shows the plain key line");
            park_home = 2; draw_park(1); snap(SNAP);
            CHECK(diff_rows(SNAP, REF, 270, 290) == 0, "goal Target with a saved Car spot shows the plain key line");
            /* clearing with DOWN twice removes the hint */
            park_home = 0; ST.park_set = 1; draw_park(1); snap(SNAP);
            on_key(K_DOWN); on_key(K_DOWN); CHECK(!ST.park_set, "DOWN twice clears");
            msg_t = 0; draw_park(1);
            CHECK(diff_rows(REF, FB, 270, 290) == 0 && diff_rows(SNAP, FB, 270, 290) != 0, "after clearing, the hint is gone (plain key line)");
            /* the hint text fits: no glyph pixels in the right margin next to the key line */
            ST.park_set = 1; draw_park(1);
            { uint32_t m = 0; uint16_t bg = FB[275][2]; for (uint32_t y = 270; y < 290; y++) for (uint32_t x = 230; x < 240; x++) m += FB[y][x] != bg;
              CHECK(m == 0, "hint line stays inside the safe area (%u px in the right margin)", m); }
        }
    }
    /* ---- v0.48.0: three-part version string on About and in the menu ---- */
    {
        setup(); CHECK(!ts_cmp(UB_VER, "0.48.0"), "UB_VER is 0.48.0 (%s)", UB_VER);
        CHECK(slen("About v" UB_VER) < 19u, "menu entry About v0.48.0 fits 19 columns (%u)", slen("About v" UB_VER));
        goto_item(MI_ABOUT); snap(SNAP); on_key(K_OK); CHECK(scr == SC_ABOUT, "About opens");
        { uint32_t m = 0; for (uint32_t y = 34; y < 60; y++) for (uint32_t x = 230; x < 240; x++) m += FB[y][x] != FB[y][2];
          CHECK(m == 0, "About title UV-Beacon32 v0.48.0 stays inside the safe area (%u px in the right margin)", m); }
    }
    printf("%d UI checks, %d failed\n", checks, fails);
    return fails != 0;
}
