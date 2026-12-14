static void shot(const char *d, const char *n) { char p[512]; snprintf(p, sizeof p, "%s/%s.ppm", d, n); dump(p); }
#define HD(x) ((int32_t)((x) * 600000.0))
static void base(void)
{
    set_defaults(); ub_ext_defaults(&E); is_day = 1;
    memcpy(S.call, "DC7LR", 6);
    g_fix = 1; g_valid = 1; g_sats = 9; g_lati = HD(48.1372); g_loni = HD(11.5756); g_kn10 = 228; kmh10 = 423; g_course = 75;
    alt_ok = 1; alt_m = 548; batt = 166; up_s = 4000;
    ub_clk_gps(&CLK, RENDER_UTC, up_s, 1);
    ST.last_set = 1; ST.last_lat = g_lati; ST.last_lon = g_loni;
    memset(&PR, 0, sizeof PR); for (int i = 0; i < 88; i++) ub_prof_add(&PR, 520 + (int)(40.0 * sin(i / 9.0)) + i / 2);
    pal_set(theme_now());
}
static void scenes(const char *d)
{
    base(); scr = SC_TRACK; lcd_clear(); draw_track(1); shot(d, "tracker");
    base(); scr = SC_SPEEDO; lcd_clear(); draw_speedo(1); shot(d, "speedo");
    base(); ST.park_set = 1; ST.park_lat = HD(48.1405); ST.park_lon = HD(11.5600); park_home = 0; scr = SC_PARK; lcd_clear(); draw_park(1); shot(d, "park");
    base(); ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JN58TD12AB", 10); park_home = 2; scr = SC_PARK; lcd_clear(); draw_park(1); shot(d, "target");
    base(); { uint8_t *x = XF + UB_RT_BASE; int32_t *pt = (int32_t *)(x + 16); int n = 60;
        for (int i = 0; i < n; i++) { pt[2 * i] = HD(48.02 + i * 0.0040 + 0.012 * sin(i / 6.0)); pt[2 * i + 1] = HD(11.40 + i * 0.0058); }
        ub_rt_mkhdr((uint32_t)n, 0, x); }
      scr = SC_MAP; map_scanned = 0; map_enter(); map_z = 3; map_center_gps(); lcd_clear(); draw_map(1); { char rp[600]; FILE *rf; snprintf(rp, sizeof rp, "%s/map_route.txt", d); rf = fopen(rp, "w");
          for (int i = 0; i < 60; i++) { int32_t a[2], qx, qy; fl_read(0, UB_RT_BASE + 16u + (uint32_t)i * 8u, (uint8_t *)a, 8); ub_map_project(&maps[map_i], a[0], a[1], &qx, &qy); fprintf(rf, "%d %d\n", map_sx(qx, g_zm), map_sy(qy, g_zm)); } fclose(rf); } shot(d, "map");
    base(); scr = SC_MENU; mlev = 1; mcat = 5; { uint32_t ce; cat_rng(5, &mi, &ce); mi_top = mi; mi = mi + 6u; } lcd_clear(); draw_menu(1); shot(d, "menu");
    base(); scr = SC_KEYS; keys_pg_i = 4; lcd_clear(); draw_keys(); shot(d, "keys");
    base(); scr = SC_KEYS; keys_pg_i = 6; lcd_clear(); draw_keys(); shot(d, "keys6");
    base(); scr = SC_KEYS; keys_pg_i = 5; lcd_clear(); draw_keys(); shot(d, "keys_fm");
    base(); E.fm_f = 1035; E.fm_pre[0] = 945; E.fm_pre[1] = 1035; E.fm_pre[2] = 885; fm_run = 1; scr = main_scr = SC_FM; lcd_clear(); draw_fm(1); shot(d, "fm"); fm_run = 0; E.fm_f = 0; E.fm_pre[0] = E.fm_pre[1] = E.fm_pre[2] = 0;
    base(); scr = SC_MENU; mlev = 1; mcat = 3; { uint32_t ce; cat_rng(3, &mi, &ce); mi_top = mi; while (mnav[mi] != MI_KNOB) mi++; } lcd_clear(); draw_menu(1); shot(d, "menu_knob");
    base(); ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JO21AB", 6); edit_open(MI_TGT, E.tgt, 10, 0); shot(d, "edit_locator");
    base(); ub_ext_set(&E, UB_BS_TARGET, (const uint8_t *)"JO21AB12AB", 10); scr = SC_MENU; mlev = 1; mcat = 5; { uint32_t ce; cat_rng(5, &mi, &ce); mi_top = mi; mi = mi + 6u; } lcd_clear(); draw_menu(1); shot(d, "menu_target");
}
