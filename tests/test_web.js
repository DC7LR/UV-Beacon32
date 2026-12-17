// Node test of the web companion: GPX output matches the firmware's C formatter, flash image checks, scrambling.
const fs = require("fs"), path = require("path");
const html = fs.readFileSync(path.join(__dirname, "..", "index.html"), "utf8");
const js = html.slice(html.indexOf("<script>") + 8, html.lastIndexOf("<\/script>"));
const m = { exports: {} }; new Function("module", "navigator", "document", js)(m, {}, undefined);
const W = m.exports; let fails = 0, n = 0;
const check = (c, msg) => { n++; if (!c) { fails++; console.log("FAIL", msg); } };
const img = W.image(); check(img.length === W.FW.len, "embedded image length/CRC/vectors");
const bin = fs.readFileSync(path.join(__dirname, "..", "bin", "uv-beacon32.bin"));
check(Buffer.compare(Buffer.from(img), bin) === 0, "embedded image equals bin/uv-beacon32.bin");
const vec = fs.readFileSync(path.join(__dirname, "gpx_vector.txt"), "utf8").trim();
const p = { utc: Date.UTC(2026, 11, 13, 14, 36, 5) / 1000, lat: Math.round(51.02 * 600000), lon: Math.round(-4.04 * 600000), alt: 523 };
check(W.gpxPoint(p) === vec, "JS GPX point == C GPX point\n  " + W.gpxPoint(p) + "\n  " + vec);
const b = new Uint8Array(1024).map((_, i) => i & 255), s = W.scramble(Uint8Array.from(b), 4, 44);
check(W.scramble(Uint8Array.from(s), 4, 44).every((x, i) => x === b[i]), "scramble is its own inverse");
check(W.scramble(Uint8Array.from(b), 0, 44).every((x, i) => x === b[i]) && W.scramble(Uint8Array.from(b), 3, 44).every((x, i) => x === b[i]), "blocks 0 and k%3==0 plain");
check(W.crc16([0x42, 0, 0, 0]) === 0x83F4, "enter-update frame CRC matches the loader's AA 42 00 00 00 83 F4 EF");
const hdr = new Uint8Array(4096).fill(0xFF); hdr.set([0x55, 0x42, 0x47, 0x58, 1, 0, 0, 0, 7, 0, 0, 0]); const c = W.crc16(hdr.subarray(0, 12)); hdr[12] = c & 255; hdr[13] = c >> 8;
check(W.sectorHead(hdr) === 7, "GPX sector header parsed");
const dv = new DataView(hdr.buffer); dv.setUint32(16, p.utc, true); dv.setInt32(20, p.lat, true); dv.setInt32(24, p.lon, true); dv.setInt16(28, 523, true);
const pts = W.parseSector(hdr); check(pts.length === 1 && W.gpxPoint(pts[0]) === vec, "GPX point parsed from flash bytes");
check(/<gpx version="1.1"/.test(W.buildGpx(pts, "t")) && /<trkseg>/.test(W.buildGpx(pts, "t")), "GPX 1.1 document");

// ---------- v0.2 static checks: version, privacy, flash guard, safe-area drawing, help texts ----------
const rd = (...p) => fs.readFileSync(path.join(__dirname, "..", ...p), "utf8");
const ub32 = rd("firmware", "ub32.c"), uba = rd("firmware", "ub32_a.h"), core = rd("firmware", "core", "ub_core.c"), coreh = rd("firmware", "core", "ub_core.h");
const tpl = rd("web", "index.template.html"), readme = rd("README.md"), tcore = rd("tests", "test_core.c"), tweb = rd("tests", "test_web.js");
check(/#define UB_VER "0\.48\.0"/.test(uba), "firmware version string 0.41");
check(W.FW && html.includes("Version <b>0.48.0</b>"), "index.html shows version 0.43");
check(/Version 0\.48\.0/.test(readme) && !/Version 1\.0/.test(readme), "README version 0.43");
check(ub32.includes("put(UB_VER_MAJ); put(UB_VER_MIN);") && /UB_VER_MAJ 0u/.test(uba) && /UB_VER_MIN 48u/.test(uba), "cable V reply reports 0.43");
const real = ["JN" + "58KG", "JN" + "58kg", "48.27" + "06", "10.88" + "9"];
for (const [nm, src] of [["index.html", html], ["template", tpl], ["README", readme], ["ub32.c", ub32], ["ub32_a.h", uba], ["ub_core.c", core], ["test_core.c", tcore], ["test_web.js", tweb.replace(/const real = .*\n/, "")]])
  check(!real.some(s => src.includes(s)), "no real locator / QTH coordinates in " + nm);
check(html.includes("JO21AB") && tpl.includes("JO21AB") && readme.includes("JO21AB"), "placeholder JO21AB kept in web page + README");
check(readme.includes("## Roadmap (v2)") && /Bluetooth Low Energy/.test(readme) && /Web Bluetooth/.test(readme), "README keeps the v2 BLE roadmap");
check(/#define UB_FLASH_MIN\s+0x170000u/.test(coreh), "UB_FLASH_MIN = 0x170000");
check(/static int fl_erase[\s\S]{0,200}if \(a < UB_FLASH_MIN \|\| a >= UB_FLASH_END\) return 0;/.test(uba) && /static int fl_prog[\s\S]{0,200}if \(a < UB_FLASH_MIN \|\| a \+ n > UB_FLASH_END\) return 0;/.test(uba), "board flash erase/program refuse < 0x170000");
check(!/xf_byte\(0x(20|02|D8|C7|60)\)/.test(ub32), "ub32.c issues no raw flash erase/program commands");
check((uba.match(/xf_byte\(0x(20|02|D8|C7|60)\)/g) || []).length === 2, "only the two guarded flash commands exist (sector erase 0x20, page program 0x02)");
check(/#define UB_SAFE\s+10\b/.test(coreh) && /UB_SAFE_W\s+\(UB_LCD_W - 2 \* UB_SAFE\)/.test(coreh), "10 px safe margin defined");
const rawDraw = ub32.split("\n").filter(l => /(^|[^_a-z])(text|lcd_rect|lcd_window)\(/.test(l));
check(rawDraw.length === 0, "ub32.c draws only through the safe-area wrappers (rect/stxt): " + rawDraw.join(" | "));
check(/static void rect\([^)]*\)\n\{\n\s+if \(ub_clip_safe/.test(uba) && /static void stxt[\s\S]{0,200}if \(x < SX \|\| y < SY \|\| y \+ \(int32_t\)f->h > SB\) return;/.test(uba), "wrappers clip to the safe area");
check(/if \(x < SX \|\| x \+ f->w \* 2u > SR \|\| y < SY \|\| y \+ f->h \* 2u > SB\) break;/.test(uba), "big speedo digits stay inside the safe area");
{ // every literal y used for text rows lies within 10..293 (17 px font -> ends by 310)
  const ys = [...ub32.matchAll(/row\(&F_(SML|MED), (\d+),/g)].map(m => [m[1], +m[2]]);
  check(ys.length > 60 && ys.every(([f, y]) => y >= 10 && y + (f === "MED" ? 23 : 17) <= 310), "all text rows inside 10..310 (" + ys.length + " rows)"); }
// units + standstill (0.2)
check(/case MI_UNITS: a = lput\(0, k \? "Imperial mi\/mph" : "Metric km\/h"\)/.test(ub32), "Units subpage labels Metric / Imperial (fit the larger font)");
check(/MH\(3\)[^;]*MI_UNITS/.test(ub32.match(/mnav\[\] = \{[\s\S]*?\};/)[0]), "Units sits in Display & Theme");
check(/case MI_UNITS: return S\.imperial & 1u/.test(ub32) && /case MI_UNITS: S\.imperial = \(uint8_t\)k/.test(ub32), "Units get/set bound to S.imperial");
check(/ub_alt_help\(\(int\)S\.imperial, 0\)/.test(ub32) && /ub_alt_help\(\(int\)S\.imperial, 1\)/.test(ub32), "Send-altitude help is dynamic");
check(!/ ?\* 3281/.test(ub32) && !/S\.imperial \? " ft" : " m"/.test(ub32), "no hand-rolled unit conversions left in ub32.c");
check(/ub_ft\(\(uint32_t\)alt_m\)/.test(uba), "RF altitude stays feet");
check(/case MI_STAND: return UB_NSTAND;/.test(ub32) && /UB_STAND_S\(S\.stand_i\)/.test(ub32), "Standstill uses 12 options and 32-bit seconds");
check(/uint32_t standstill_s;/.test(coreh) && /ub_stand_min\[UB_NSTAND\] = \{ 0, 15, 30, 60, 120, 240, 360, 480, 600, 720, 1080, 1440 \}/.test(core), "standstill_s is uint32_t; list up to 24 h");
check(/lput\(0, "DIR "\)/.test(ub32) && /mini_compass_bg\(SR - 12, 279, C_BG\)/.test(ub32) && /ub_heading_valid\(\(int\)g_fix/.test(ub32), "Speedo shows direction of travel + mini compass");
{ // unified status bar: one helper for Home, Speedo and Map (same 22 px bar; GPS/sats/heading/battery identical)
  const body = n => (ub32.match(new RegExp("static void " + n + "\\(int full\\)\\n\\{[\\s\\S]*?\\n\\}\\n")) || [""])[0];
  const home = body("draw_track"), spd = body("draw_speedo"), map = body("draw_map");
  check(/static void status_bar\(const char \*label\)/.test(ub32) && (ub32.match(/rect\(SX, SY, SW, 21, C_TILE\)/g) || []).length === 2, "one shared status_bar(label) (+ top_bar for menus)");
  check(/status_bar\(0\)/.test(home) && /status_bar\(0\)/.test(spd) && /status_bar\(maps\[map_i\]\.name\)/.test(map), "Home, Speedo and Map all draw status_bar");
  check(!/top_bar\(/.test(home + spd + map), "no screen of the three uses the old title bar");
  check(/status_bar\(maps\[map_i\]\.name\); map_marker\(\)/.test(map), "Map refreshes the status bar on every live update (not only on full redraw)");
  check(!/SAT /.test(spd) && !/GPS OK/.test(spd), "Speedo has no SAT/GPS text duplicating the status bar");
  check(/#define MAP_Y0 34\b/.test(ub32) && /rect\(SX, SY, SW, 21, C_TILE\)[\s\S]{0,900}rect\(SX, SY \+ 21, SW, 1, C_ACCENT\)/.test(ub32), "map window starts below the status bar (y 34 > bar end 32)"); }
// menu: enum, groups, help texts
const en = ub32.match(/enum \{ (MI_PROF[\s\S]*?) MI_N \};/)[1].split(",").map(s => s.trim()).filter(Boolean);
const hb = ub32.match(/mi_help\[MI_N\]\[2\] = \{([\s\S]*?)\n\};/)[1];
const pairs = [...hb.matchAll(/\{ "([^"]*)", "([^"]*)" \}/g)];
check(pairs.length === en.length, "two-line help for every one of the " + en.length + " menu items (" + pairs.length + ")");
check(pairs.every(p => p[1].length > 0 && p[2].length > 0 && p[1].length <= 27 && p[2].length <= 27), "help lines fit 27 characters: " + pairs.filter(p => p[1].length > 27 || p[2].length > 27).map(p => p[1] + "/" + p[2]).join(";"));
const cse = pairs[en.indexOf("MI_CSE")]; check(cse && /course/i.test(cse[1] + cse[2]) && /speed/i.test(cse[1] + cse[2]) && /090\/045/.test(cse[2]), "CSE/SPD help explains course + speed (" + (cse && cse[1] + " / " + cse[2]) + ")");
const ab = pairs[en.indexOf("MI_ABOUT")]; check(ab && /licen/i.test(ab[1] + ab[2]), "About has its own help");
const nav = ub32.match(/mnav\[\] = \{([\s\S]*?)\};/)[1];
check((nav.match(/MH\(\d\)/g) || []).length === 6 && en.every(e => nav.includes(e)), "menu grouped into 6 sections and every item reachable");
check(/IDENTITY & SYMBOL/.test(ub32) && /BEACONING & RADIO/.test(ub32) && /PRIVACY ZONES/.test(ub32) && /DISPLAY & THEME/.test(ub32) && /TOOLS & DATA/.test(ub32), "section headings");
check(/static void cat_rng/.test(ub32) && /mi = mi \+ 1u < ce \? mi \+ 1u : cs/.test(ub32), "cursor stays inside the open category");
check(/if \(opt_count\(i\)\) \{ sub_open\(i\); return; \}/.test(ub32) && /case MI_RAD: return P\.radius_i/.test(ub32) && /case MI_Z1R: case MI_Z2R: case MI_Z3R: case MI_Z4R:/.test(ub32), "OK on a list option opens its subpage (Move radius, zone radius ...)");
check(/"Auto Sun", "Dark", "Night Red", "Day"/.test(uba) && /return S\.theme \? S\.theme : is_day \? 1u : 2u;/.test(uba) && /ub_is_day\(now_utc/.test(ub32), "themes incl. Auto Sun via ub_is_day kept");
check(/case SC_ABOUT|scr == SC_ABOUT/.test(ub32) && /UV-Beacon32 v" UB_VER/.test(ub32) && /WaveX 9\.0/.test(ub32) && /GPL-3\.0/.test(ub32) && /0x170000/.test(ub32), "About page with version, WaveX credit, licence, flash info");
check(/ub_trip_day_reset\(&ST\.T, utc_now\(\)\)/.test(ub32) && /reset trip/.test(ub32), "trip stats: reset current trip (day counter)");
check(/draw_rose\(/.test(ub32) && /g_course/.test(ub32) && /ub_to_grid\(g_lati, g_loni, g\)/.test(ub32) && /ic_bt/.test(ub32) && /ic_gps/.test(ub32) && /mini_compass/.test(ub32), "home: compass rose from COG, live locator, BT + GPS icons, mini compass");
{ const ic = rd("firmware", "ub_icons.h"), tab = [...core.match(/ub_sym_tab\[UB_NSYM\]\[3\] = \{([^}]*)\}/)[1].matchAll(/"([^"]*)"/g)].map(x => x[1]);
  const ent = [...ic.matchAll(/\/\* official (\S+) ([^*]+?) \*\//g)];
  check(/GENERATED by tools\/mkicons\.py/.test(ic) && /hessu\/aprs-symbols/.test(ic) && /how\.aprs\.works/.test(ic) && /UB_IC_FROM_OFFICIAL_SET 1/.test(ic), "sprites generated from the official aprs.fi / how.aprs.works set");
  check(ent.length === 12 && ent.every((e, i) => e[1] === tab[i]), "12 official sprites in ub_sym_tab order (" + ent.map(e => e[1]).join(" ") + ")");
  check(tab.every(t => fs.existsSync(path.join(__dirname, "..", "assets", "aprs-symbols", "128", t.split("").map(ch => ch.charCodeAt(0).toString(16).toUpperCase().padStart(2, "0")).join("") + ".png"))), "official 128 px source renders present for every symbol");
  check(!/static const uint16_t icons\[/.test(uba) && !/draw_icon\(/.test(ub32 + uba), "old hand-drawn APRS icons removed");
  check(/#include "ub_icons\.h"/.test(uba) && /static void draw_sym\(/.test(uba) && /theme_now\(\) == 2u/.test(uba), "draw_sym: official colours, Night Red derived from brightness");
  check(/draw_sym\(194, 40, sym_index\(P\.st, P\.sc\), 2, C_BG\)/.test(ub32), "Home: own official symbol 32x32");
  check(/draw_sym\(x - 8, y - 8, sym_index\(P\.st, P\.sc\), 1, 0\)/.test(ub32) && /x - 8 < SX \|\| x \+ 8 >= SR \|\| y - 8 < MAP_Y0 \|\| y \+ 8 >= MAP_Y1/.test(ub32), "Map: own position drawn with the official symbol, clipped to the map window");
  check(/if \(mnav\[j\] == MI_SYM\) draw_sym\(/.test(ub32) && /if \(sub_item == MI_SYM\) draw_sym\(SX \+ 196, y \+ 5, k, 1, 0\)/.test(ub32), "Menu row + symbol subpage show the official pictograms");
  const syms = html.match(/<div class="feat sym"[^>]*><img src="data:image\/png;base64,[^"]+" width="48" height="48" alt="APRS [^"]+"><br><b>[^<]+<\/b> <code>[^<]+<\/code><\/div>/g) || [];
  check(syms.length === 12 && tab.every(t => html.includes("<code>" + t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") + "</code>")) && !html.includes("__SYMS__"), "web flasher: 12 official symbol icons with codes");
  check(/hessu\/aprs-symbols/.test(html) && /how\.aprs\.works\/aprs-symbols/.test(html), "web flasher credits the official symbol source"); }
// ---------- v0.3: offline map, satellites, lubber triangle, category menu, 4 zones, auto beacon ----------
{ const M = W.MAPS, fw = W.FW.len, region = W.mapRegion(fw), free = W.mapFree(fw);
  check(region % 2048 === 0 && region >= fw && region - fw < 2048 && free === 122880 - region, "map area 2 KB aligned after the firmware (" + region + ")");
  check(M.free === free, "embedded packs sized for this firmware's free flash (" + M.free + ")");
  check([1, 2, 3, 4].every(n => W.mapTier(n) === n) && W.mapTier(0) === 0 && W.mapTier(5) === 0, "tier = 1..4 states");
  check(W.mapBudget(fw, 1) === (free & ~3) && W.mapBudget(fw, 4) === ((free / 4) & ~3), "inverse tier budget");
  const codes = ["SH","HH","NI","HB","NW","HE","RP","BW","BY","SL","BE","BB","MV","SN","ST","TH"];
  check(M.packs.length === 65 && codes.every(c => [1, 2, 3, 4].every(t => M.packs.some(p => p.code === c && p.tier === t))), "16 states x 4 tiers + overview embedded");
  let allok = true, budgetok = true;
  for (const p of M.packs) { const b = Uint8Array.from(atob(p.b64), ch => ch.charCodeAt(0)), h = W.parseUbm(b);
    if (!h || h.len !== p.size || h.tier !== p.tier || h.region !== p.region) allok = false;
    if (p.tier && p.size > W.mapBudget(fw, p.tier)) budgetok = false; }
  check(allok, "every pack: UBM3 magic, CRC, length, tier, region");
  check(budgetok, "every tier pack within its budget");
  const ov = M.packs.find(p => p.tier === 0); check(ov && ov.size <= 10240, "Germany overview " + (ov && ov.size) + " bytes (<= 10 KB)");
  const bad = Uint8Array.from(atob(ov.b64), ch => ch.charCodeAt(0)); bad[100] ^= 1; check(W.parseUbm(bad) === null, "corrupted pack rejected by CRC");
  // worst case: the 4 largest Tier-4 states
  const t4 = M.packs.filter(p => p.tier === 4).sort((a, b) => b.size - a.size).slice(0, 4).map(p => p.code);
  const pv4 = W.mapPreview(fw, "states", t4); check(pv4.ok && pv4.tier === 4 && pv4.total <= 122880 && pv4.packs.length === 4, "4 largest Tier-4 states fit (" + pv4.total + " bytes)");
  const pv1 = W.mapPreview(fw, "states", ["BY"]); check(pv1.ok && pv1.tier === 1 && pv1.packs[0].tier === 1 && pv1.total <= 122880, "1 state uses Tier 1 (" + pv1.mapBytes + " bytes)");
  const pv5 = W.mapPreview(fw, "states", ["BY","BW","NI","NW","HE"]); check(!pv5.ok && pv5.packs.length === 0, "5 states refused (hard cap 4)");
  const pv0 = W.mapPreview(fw, "states", []); check(!pv0.ok, "no state picked -> flashing disabled");
  check(W.mapPreview(fw, "none", []).total === fw && W.mapPreview(fw, "de", []).ok, "No Map / Germany Overview modes");
  check(!W.mapPreview(118000, "states", ["BY"]).ok, "overflow guard: too-big selection is not ok");
  const im = W.buildImage(img, pv4.packs); check(im.length === pv4.total && im.length <= 122880 && im.subarray(0, img.length).every((x, i) => x === img[i]), "spliced image starts with the firmware");
  check(im.subarray(img.length, region).every(x => x === 0xFF) && W.parseUbm(im.subarray(region)) !== null, "padding 0xFF, first pack at the 2 KB boundary");
  let threw = false; try { W.buildImage(new Uint8Array(118000), pv1.packs); } catch (e) { threw = true; } check(threw, "buildImage refuses > 122,880 bytes");
  check(Math.ceil(im.length / 1024) <= 120, "spliced image fits the loader's 120 blocks");
  check(/__map_start = ALIGN\(__ota_end, 0x800\);/.test(rd("firmware", "link.ld")) && /ub_map_scan\(__map_start, 0x0801F000u/.test(ub32), "firmware finds packs at __map_start (linker symbol)");
  check(/GeoBasis-DE \/ BKG \(2026\) dl-de\/by-2-0/.test(html) && /Map: \(c\) GeoBasis-DE \/ BKG/.test(ub32) && /\(2026\) dl-de\/by-2-0/.test(ub32), "BKG attribution in web footer + About");
  check(/Maximum 4 Bundeslaender/.test(tpl) && /mapmode/.test(tpl) && /mappreview/.test(tpl) && /btnBin/.test(tpl), "map card: modes, cap message, live preview, .bin download");
  check(/No map loaded -/.test(ub32) && /select in web flasher/.test(ub32), "radio fallback when no map is loaded");
  check(/SC_TRACK, SC_SPEEDO, SC_PARK, SC_MAP, SC_FM/.test(ub32) && /#define MAP_Y0 34/.test(ub32) && /#define MAP_Y1 290/.test(ub32) && /x >= SX && x < SR && y >= MAP_Y0 && y < MAP_Y1/.test(ub32), "Map view in the # cycle, drawn inside the safe margin");
  check(/k == K_UP && map_z < 6u/.test(ub32) && /k == K_P1 \|\| k == K_P2/.test(ub32), "zoom with UP/DOWN, switch states with P1/P2");
  check(/C_GREEN : ty == UB_ML_MINOR/.test(ub32), "forests drawn green (theme palette, Night Red safe)"); }
check((ub32.match(/ub_fmt_sats\(\(int\)gps_on, g_sats, sv \+ 4\)/g) || []).length === 1 && /stxt\(&F_SML, SX \+ 126, 41, sv/.test(ub32) && /lnum\(0, g_sats > 99u \? 99u : g_sats, 1\); rowx\(&F_SML, 111, SY \+ 2, 2, fixc, C_TILE\)/.test(ub32), "satellite count: Home card + the shared status bar (Home, Speedo, Map)");
check(/rect\(v\[0\] - hw, y, 2 \* hw \+ 1, 1, C_BLUE\)/.test(ub32) && /lubber\(cx, cy, r\);/.test(ub32), "fixed blue triangle on the compass rose");
{ const hw = rd("firmware", "wx_hw.h"); check(/#define C_BLUE\s+0x29u/.test(hw), "triangle uses palette colour C_BLUE (bright blue; the Night Red palette remaps it to red)"); }
check(/static const char \*const cat_help\[6\]\[2\]/.test(ub32) && /if \(!mlev\) \{/.test(ub32) && /mlev = 0; draw_menu\(1\);/.test(ub32), "settings top level shows only the 6 categories");
{ const ch = [...ub32.match(/cat_help\[6\]\[2\] = \{([\s\S]*?)\n\};/)[1].matchAll(/\{ "([^"]*)", "([^"]*)" \}/g)];
  check(ch.length === 6 && ch.every(p => p[1].length <= 27 && p[2].length <= 27), "6 category help pairs <= 27 chars"); }
check(/scr == SC_MENU && !mlev[\s\S]{0,600}K_BACK\) \{ if \(settings_dirty\) save_settings\(\); scr = main_scr;/.test(ub32), "Back from categories -> Home; Back from items -> categories");
check(!/MI_Z1N|MI_Z2N/.test(ub32) && /MI_Z3N/.test(ub32) && /MI_Z4N/.test(ub32), "Home / Work have no rename entry; zones 3 + 4 do");
check(/ub_cfg_zones\(&S, z\); for \(uint32_t i = 0; i < UB_NZONES/.test(ub32) && /ub_beacon_decide\(&c, &BS, up_s, g_lati, g_loni, kmh10 \/ 10u, g_course, z, UB_NZONES\)/.test(ub32), "all 4 zones suppress automatic beacons");
{ const i = en.indexOf("MI_AUTOB"), hp = pairs[i]; check(hp && hp[1] === "Master switch for automatic" && hp[2] === "beacons (PTT still works).", "Auto beacon help text");
  check(/MH\(1\), MI_AUTOB, MI_FREQ/.test(nav), "Auto beacon at the top of Beaconing & Radio"); }
check(/if \(ub_auto_gate\(S\.auto_beacon, auto_reason\)\)/.test(ub32) && /do_beacon\(1\)/.test(ub32) && /"BEACON OFF"/.test(ub32), "auto beacon gate; PTT manual beacon unchanged; BEACON OFF status");
// ---------- v0.4: map labels / roads / scale, larger Settings font, Home compass, BLE driver + Web Bluetooth ----------
check(/#define UB_VER "0\.48\.0"/.test(uba) && /UB_VER_MIN 48u/.test(uba), "firmware version 0.42 (v0.4 checks)");
check(html.includes("Version <b>0.48.0</b>") && /Version 0\.48\.0/.test(readme), "index.html + README show 0.42 (v0.4 checks)");
check(/ub_lbl_place\(box, &nb, 32u/.test(ub32) && ub32.includes("stxt_trans(&F_SML") && ub32.includes("tiny_trans(lx, ly"), "map labels: collision boxes, transparent text, compact font at overview");
check(!/stxt\(&F_SML, sx \+ 4, sy - 17, nm, C_TEXT, C_BG\)/.test(ub32), "no opaque label boxes any more");
check(/digit_of\[k\] == 5u\) \{ map_nolbl \^= 1u/.test(ub32) && ub32.includes('"5:Lbl 0:GPS"'), "key 5 toggles labels, footer hint");
check(/pen\.thick = ty == UB_ML_MOTOR \|\| ty == UB_ML_FED/.test(ub32), "motorways + federal roads 2 px");
check(ub32.includes("ub_scale_pick(ub_map_mm_px(maps[map_i].step, g_zm), (int)S.imperial, 40u, t)") && !/" T" : " DE"/.test(ub32), "real km/mi scale bar instead of T1");
{ const x0 = 10 + 22, maxEnd = x0 + 40 + 4 + 7 * 8, hint = 230 - 8 * 12; check(maxEnd <= hint && 293 + 17 <= 310 && 299 + 6 <= 310, "map footer: bar + label + 5:Lbl hint fit inside 10..230 / ..310"); }
check(/#define MROWS 8u/.test(ub32) && /#define MROW_H 26/.test(ub32) && /rowx\(&F_MED, SX \+ 6, y \+ 1, MCOLS/.test(ub32), "Settings rows use F_MED");
check(34 + 8 * 26 <= 248 && 10 + 6 + 19 * 11 <= 230, "Settings rows: 8 x 26 px above the help box, 19 columns inside 230");
check(ub32.includes("ub_card16(g_course)") && /lput\(5, ub_card16\(g_course\)\)/.test(ub32), "Home heading shows the 16-point compass name");
check(ub32.includes("void ble_isr(void)") && ub32.includes("R32(GPIOC + BSRR) = BT_PWR") && ub32.includes("ble_pins(1)") && ub32.includes("u1_speed(ble_brr())"), "BLE driver: PC5 power, PB6/PB7 routing, speed hunt");
check(ub32.includes("if (gps_on) gps_stop();") && ub32.includes("gps_start(); gps_cycle_t = up_s;") && ub32.includes("if (!ble_on) {"), "BLE pauses the GPS and restores it");
check(ub32.includes("ble_link() ? C_BLUE : ble_on ? C_ACCENT : C_DIM"), "status bar BT icon lit when BLE is on / linked");
check(["'V'", "'R'", "'C'", "'W'", "'S'", "'X'", "'U'", "'Q'"].every(k => ub32.includes("cmd == " + k)), "BLE frame commands V R C W S X U Q");
check(/addr >= UB_FLASH_MIN && addr \+ n <= UB_FLASH_END\) \{\s*fl_read/.test(ub32), "BLE GPX read stays in the >= 0x170000 window (read only)");
check(ub32.includes("if (a < 0x08001000u || a >= 0x0801F000u) return 0;") && ub32.includes('__attribute__((section(".ota"), noinline, used)) void ota_run'), "BLE update = WaveX ota_run in RAM, loader + tail refused");
{ const bf0 = ub32.slice(ub32.indexOf("static void ble_frame"), ub32.indexOf("static void ble_poll")); check(!/fl_erase\(|fl_prog\(/.test(bf0) && (bf0.match(/ub_fl_write/g) || []).length === 1 && /ub_rt_write_ok\(addr, len\) && ub_fl_write\(&FL, UB_RT_BASE \+ addr/.test(bf0), "BLE commands write external flash only into the guarded route region (v0.42)"); }
check(tpl.includes("navigator.bluetooth.requestDevice") && tpl.includes('id="btnBleFlash"') && tpl.includes('id="btnBleGpx"') && tpl.includes('id="btnCfgWrite"') && tpl.includes('id="btnBeacon"'), "Web Bluetooth section: connect, flash, GPX, config, beacon");
check(W.BLE_SVC === 0xffe0 && W.BLE_CHR === 0xffe1, "BLE service FFE0 / characteristic FFE1");
check(W.crc32done(Array.from("123456789", c => c.charCodeAt(0))) === 0xCBF43926, "JS CRC-32 check value");
{ const im = new Uint8Array(2500).map((_, i) => (i * 7) & 255), p1 = W.otaPage(im, 2);
  check(p1.length === 1032 && p1[0] === 0xA5 && p1[1] === 0x5A && p1[2] === 2 && p1[3] === 0 && p1[4] === im[2048] && p1[4 + 451] === im[2499] && p1[4 + 452] === 0xFF, "OTA page: A5 5A page16 + 1024 bytes FF padded");
  const crc = p1[1028] | p1[1029] << 8 | p1[1030] << 16 | (p1[1031] << 24 >>> 0); check((crc >>> 0) === W.crc32done(p1.subarray(4, 1028)), "OTA page CRC32 little-endian");
  const u = W.otaStart(im); check(u[0] === 0x5A && u[1] === 0xA5 && u[2] === 0x55 && u[7] === 8 && (u[8] | u[9] << 8) === 2500 && W.crc16(u.subarray(2, 16)) === ((u[16] << 8) | u[17]), "U frame: len32 + crc32 in 5A A5 framing"); }
check(W.bleChunks(new Uint8Array(45)).map(c => c.length).join() === "20,20,5", "BLE writes in 20-byte chunks");
{ const b = new Uint8Array(W.CFG_LEN); b.set([68, 67, 48, 65, 66]); b[8] = 1; b[9] = 5; b[20] = 2; b[25] = 1; new DataView(b.buffer).setUint32(32, 14482500, true);
  const po = 36 + 50; b[po + 8] = 47; b[po + 9] = 91; b[po + 10] = 7; b[po + 12] = 3; b.set([104, 105], po + 14); b.set([67, 97, 109, 112], 312); b[338] = 1;
  const c = W.parseCfg(b); check(c && c.call === "DC0AB" && c.prof === 1 && c.freq === 5 && c.customF === 14482500 && c.sym === "/[" && c.ssid === 7 && c.power === 3 && c.comment === "hi" && c.z3 === "Camp" && c.auto === 1 && c.theme === 2 && c.imperial === 1, "settings record parsed (config v3 offsets)");
  const fr = W.cfgFrames(c); check(fr[0][2] === 0x57 && fr[0][8] === W.BS.PROF && fr.every(f => W.crc16(f.subarray(2, f.length - 2)) === ((f[f.length - 2] << 8) | f[f.length - 1])), "config write frames: profile first, valid CRC");
  check(fr.some(f => f[8] === W.BS.SYM && f[9] === 6) && fr.some(f => f[8] === W.BS.CFREQ), "config frames carry symbol index + custom frequency"); }
check(W.SYMS.length === 12 && W.SYMS[0] === "/>", "web symbol list = firmware order");

// ---------- v0.41: BLE chunked read / pacing / reassembly, time + position sync, hierarchical remote control, map previews, German weekdays ----------
check(/#define UB_VER "0\.48\.0"/.test(uba) && /UB_VER_MIN 48u/.test(uba), "firmware version 0.42 (V reply 0.42)");
check(html.includes("Version <b>0.48.0</b>") && /Version 0\.48\.0/.test(readme), "index.html + README show 0.43");
check(/date_short[\s\S]{0,500}ub_wday_de\(wd\)/.test(ub32) && !/"Sun", "Mon"/.test(ub32) && /"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"/.test(core), "German weekday abbreviations So..Sa");
{ const body = n => (ub32.match(new RegExp("static void " + n + "\\(int full\\)\\n\\{[\\s\\S]*?\\n\\}\\n")) || [""])[0], park = body("draw_park");
  check(/status_bar\(park_home == 2u \? "TO TARGET" : park_home \? "TO HOME" : "TO CAR"\)/.test(park) && !/top_bar\(/.test(park), "Back to Car uses the unified status_bar (all 4 screens)");
  check(["TO HOME", "TO CAR", "TO TARGET"].every(l => l.length <= 9), "Back to Car label fits the 9-character label slot (x 12..84, BT icon at 88)");
  check(/row\(&F_SML, 36, park_home == 2u \? C_YEL : C_DIM\)/.test(park) && /row\(&F_MED, 58, C_TEXT\)/.test(park) && /arrow\(120, 160, rel, 62/.test(park), "Back to Car body below the bar: title 36..53, distance 58..81, arrow 98..222");
  const spd = body("draw_speedo"); check(/sun_times_cached\(\)/.test(spd) && /ic_sunrise/.test(spd) && /ic_sunset/.test(spd) && /rect\(SX, 250, SW, 17, C_BG\)/.test(spd), "Speedo: sunrise/sunset row 250..267 between TIME (226..249) and DIR (269..292)");
  check(/stxt\(&F0_SML, SR - 2 - ws, 250/.test(spd) && /SR - 2 - ws - 4 - 14/.test(spd) && /draw_bits\(SX \+ 2, 253, ic_sunrise, 10, 14/.test(spd), "sun icons + times inside x 10..230 (SX+2 .. SR-2)");
  check(/lclr\(\); ub_hm_fmt\(m == UB_SUN_NONE \? 9999u : m, \(int\)S\.h12, L\);/.test(ub32), "sun times via the tested core formatter (12h/24h, --:--)"); }
check(/cmd == 'T'/.test(ub32) && /ub_sync_apply\(&CLK, fb \+ 6, len, up_s, \(int\)\(gps_on && g_fix\)/.test(ub32), "BLE T command: time/position sync with live-fix check");
check(/static uint32_t utc_now\(void\) \{ return ub_clk_now\(&CLK, up_s\); \}/.test(uba) && /ub_clk_gps\(&CLK, gt, up_s, \(int\)\(g_fix \|\| g_valid\)\)/.test(ub32), "one clock: GPS feeds it every second, BLE only as fallback");
check(!/g_fix = 1|g_sats = [1-9]/.test(ub32.slice(ub32.indexOf("static void ble_frame"), ub32.indexOf("static void ble_poll"))), "BLE sync never fakes a GPS fix or satellites");
check(/pos_ble = 0; \}/.test(ub32) && /LOCATOR \(BT\)/.test(ub32) && /static uint32_t cur_pos/.test(ub32), "BLE position: locator/map fallback, replaced by the first live fix");
check(/#define BLE_GRP 20u/.test(ub32) && /if \(\+\+ble_tx_n % BLE_GRP == 0u\) \{ ble_drain\(\); delay_ms\(BLE_GAP_MS\); \}/.test(ub32), "firmware paces BLE replies in 20-byte groups");
{ const bf = ub32.slice(ub32.indexOf("static void ble_frame"), ub32.indexOf("static void ble_poll")); check(!/[^b]put\(/.test(bf), "every BLE reply byte goes through the paced bput()");
  check(/n <= BLE_CHUNK\) && addr \+ n <= sizeof S \+ sizeof E\)/.test(bf) && /#define BLE_CHUNK 64u/.test(ub32), "C reads the settings in <= 64-byte chunks, bounded by the record"); }
check(["'V'", "'R'", "'C'", "'W'", "'S'", "'X'", "'U'", "'Q'", "'T'"].every(k => ub32.includes("cmd == " + k)), "BLE commands V R C W S X U Q + T audited");
check(tpl.indexOf('id="mapcard"') < tpl.indexOf('id="mapthumbs"') && tpl.indexOf('id="mapthumbs"') < tpl.indexOf('id="symcard"') && tpl.indexOf('<h2>Log</h2>') < tpl.indexOf('id="symcard"'), "APRS symbols moved to the bottom, below the map previews");
{ const th = W.mapThumbs(); check(th.length === 17 && th.every(t => t.svg.startsWith("<svg") && (t.svg.match(/<path /g) || []).length >= 2), "17 map previews (DE + 16 Bundeslaender) drawn from the real packs");
  check(th.every(t => !/NaN/.test(t.svg)) && th[0].tier === 0, "previews have no broken coordinates; overview first"); }
check(W.CFG_UI.length === 6 && W.CFG_UI.map(g => g.g).join("|") === "IDENTITY & SYMBOL|BEACONING & RADIO|PRIVACY ZONES|DISPLAY & THEME|POWER & LOGGING|TOOLS & DATA" && W.CFG_UI.every(g => ub32.includes('"' + g.g + '"')), "remote control = the radio's 6 menu groups");
{ const ui = W.cfgUiHtml(); check((ui.match(/<details class="grp">/g) || []).length === 6 && (ui.match(/<details class="sub">/g) || []).length === 8, "hierarchical UI: 6 groups, 4 profiles + 4 zones nested");
  const used = new Set(W.cfgFields().map(f => f.bs).filter(Boolean)); const miss = Object.entries(W.BS).filter(([k, v]) => k !== "ZONE" && k !== "ZNAME" && !used.has(v));
  check(!miss.length && W.cfgFields().some(f => f.zone === 3 && f.k.endsWith(".name")), "every BLE setter has a field in the UI: " + miss.map(m => m[0]).join(","));
  const hdr = coreh.match(/enum \{ UB_BS_CALL = 1,([\s\S]*?)UB_BS_N \};/)[1].replace(/\/\*[\s\S]*?\*\//g, "").split(",").map(s => s.trim()).filter(Boolean);
  check(hdr.length + 3 === Object.keys(W.BS).length && Object.values(W.BS).every((v, i) => v === i + 1), "web BS ids match the firmware enum (" + (hdr.length + 1) + " + target/pktf)"); }
const radioCfg = new Uint8Array(W.CFG_LEN).map((_, i) => (i * 13 + 7) & 255); radioCfg.set([68, 67, 48, 65, 66, 0, 0, 0], 0); radioCfg[8] = 2; radioCfg.set([47, 91], 36 + 100 + 8);
function mockRadio(opts = {}) { const L = new W.BleLink(); L.pace = 0; let rx = [], frames = 0; const writes = [];
  const reply = b => { const out = Uint8Array.from(b); let o = 0; const step = () => { if (o >= out.length) return; const n = Math.min(20, out.length - o); L.rx(out.subarray(o, o + n)); o += n; setTimeout(step, 1); }; setTimeout(step, 2); };
  L.send = async c => { writes.push(c.length); rx.push(...c);
    while (rx.length >= 10) { const s = rx.indexOf(0x5A); if (s < 0) { rx = []; break; } rx = rx.slice(s); if (rx[1] !== 0xA5) { rx.shift(); continue; } const len = (rx[6] << 8) | rx[7]; if (rx.length < 10 + len) break;
      const f = rx.slice(2, 10 + len); rx = rx.slice(10 + len); frames++; const cmd = String.fromCharCode(f[0]), addr = (f[1] << 16) | (f[2] << 8) | f[3], d = f.slice(6, 6 + len);
      if (opts.junk) reply([0x23, 0x55]);
      if (cmd === "C") { const n = (d[0] << 8) | d[1]; if (opts.drop && frames === 2) continue; if (len !== 2 || n > 64 || addr + n > 340) { reply([0x15, 0x41]); continue; } const b = radioCfg.subarray(addr, addr + n), k = W.crc16(b); reply([6, ...b, k >> 8, k & 255]); }
      else if (cmd === "T") { opts.t = d; reply([6, 5, 1]); } else if (cmd === "X") { reply([6]); } else reply([0x15, 0x46]); } };
  L.writes = writes; return L; }
const asyncTests = (async () => {
  { const L = mockRadio(); const b = await W.cfgReadBytes(L); check(b.length === 340 && b.every((x, i) => x === radioCfg[i]), "settings read in 6 chunks, reassembled from 20-byte notifications");
    const c = W.parseCfg(b); check(c.call === "DC0AB" && c.prof === 2 && c.profiles[2].sym === "/[" && c.profiles.length === 4 && c.zones.length === 4, "full settings parsed: 4 profiles, 4 zones"); }
  { const L = mockRadio({ junk: true }); const b = await W.cfgReadBytes(L); check(b.every((x, i) => x === radioCfg[i]), "stray bytes before the ACK are skipped"); }
  { const L = mockRadio({ drop: true }); const b = await W.cfgReadBytes(L); check(b.every((x, i) => x === radioCfg[i]), "a lost chunk reply is retried"); }
  { const L = new W.BleLink(); L.pace = 0; L.send = async () => {}; let e = null; try { await W.cfgReadBytes(L, 40, 20); } catch (x) { e = x; } check(e && /no answer at settings byte 0/.test(e.message), "silent radio: clear error, no hang"); }
  { const L = new W.BleLink(); setTimeout(() => L.rx(new Uint8Array([0x15, 0x56])), 5); const r = await W.lkReply(L, 2, 500); check(!r.ok && r.nak && r.why === "V", "NAK reason reported"); }
  { const L = new W.BleLink(); const buf = new Uint8Array([9, 9, 6, 1, 2, 9]); L.rx(new Uint8Array(buf.buffer, 2, 3)); check(L.take().join() === "6,1,2", "notification copied with byteOffset/byteLength"); }
  { const L = new W.BleLink(); let t = []; L.send = async c => t.push(performance.now()); L.pace = 20; await L.write(new Uint8Array(45)); check(t.length === 3 && t[2] - t[0] >= 38, "writes paced ~20 ms per 20-byte chunk (" + Math.round(t[2] - t[0]) + " ms)"); }
  { const o = {}; const L = mockRadio(o); const r = await W.bleSync(L, false); check(o.t && o.t.length === 5 && o.t[4] === 1 && Math.abs((o.t[0] | o.t[1] << 8 | o.t[2] << 16 | (o.t[3] << 24 >>> 0)) - Date.now() / 1000) < 5 && r.res === 5 && r.src === 1, "time sync frame: UTC now + flags, reply decoded"); }
  { const f = W.syncFrame(1797163200, { lat: 51.02, lon: -4.04 }), dv = new DataView(f.buffer); check(f[2] === 0x54 && f[7] === 13 && dv.getUint32(8, true) === 1797163200 && f[12] === 3 && dv.getInt32(13, true) === 51020000 && dv.getInt32(17, true) === -4040000, "T frame: utc + flags 3 + lat/lon 1e-6 deg"); }
  { const g = W.gridToLatLon("JO21AB"), p = W.parsePos("51.02, 4.04"); check(g && Math.abs(g.lat - 51.0625) < 1e-6 && Math.abs(g.lon - 4.0416667) < 1e-5 && p.lat === 51.02 && p.lon === 4.04 && !W.parsePos("xx") && !W.parsePos("95, 4"), "manual position: Maidenhead or lat,lon"); }
  check(/time set/.test(W.syncMsg(5, 1)) && /live GPS time/.test(W.syncMsg(2 | 8, 3)) && /live GPS fix/.test(W.syncMsg(8, 3)), "sync feedback texts (GPS priority explained)");
  { const b = Uint8Array.from(radioCfg), c = W.parseCfg(b), d = structuredClone(c); d.bright = 50; d.profiles[1].comment = "x"; d.zones[3].name = "Camp";
    const fr = W.cfgFrames(d, c), ids = fr.map(f => f[8]); check(ids.join() === [W.BS.PROF, W.BS.COMMENT, W.BS.PROF, W.BS.BRIGHT, W.BS.ZNAME].join() && fr[1][9] === 120 && fr[2][9] === 2, "save sends only changed values, profile fields to their profile, active profile restored"); }
  check(W.REBOOT_MSG.includes("TOOLS &amp; DATA") && W.REBOOT_MSG.includes("Bluetooth BLE") && W.linkLost(new Error("GATT Server is disconnected. Cannot perform GATT operations.")), "Restart radio: friendly reboot message, GATT disconnect caught");
  check(/bleRebooting = true/.test(tpl) && /catch \(e\) \{ \/\* the radio drops the link while restarting: expected \*\/ \}/.test(tpl), "restart swallows the expected disconnect");
  /* ---- v0.45: Bluetooth GPX download - long replies are lost by the BLE serial module (reproduced here) ---- */
  { const flash = new Uint8Array(0x80000).fill(0xFF), h = new Uint8Array(16); h.set([0x55, 0x42, 0x47, 0x58, 1, 0, 0, 0, 5, 0, 0, 0]); const k = W.crc16(h.subarray(0, 12)); h[12] = k & 255; h[13] = k >> 8; flash.set(h, 0);
    const dv = new DataView(flash.buffer); for (let i = 0; i < 3; i++) { const o = 16 + i * 16; dv.setUint32(o, 1797163200 + i, true); dv.setInt32(o + 4, 30612000 + i, true); dv.setInt32(o + 8, 2427600, true); dv.setInt16(o + 12, 500, true); flash[o + 14] = 30; }
    const bleRadio = maxReply => { const L = new W.BleLink(); L.pace = 0; let rx = []; L.reads = [];
      const reply = b => { const out = Uint8Array.from(b); let o = 0; const step = () => { if (o >= out.length) return; L.rx(out.subarray(o, Math.min(o + 20, out.length))); o += 20; setTimeout(step, 1); }; setTimeout(step, 2); };
      L.send = async c => { rx.push(...c); while (rx.length >= 10) { const s = rx.indexOf(0x5A); if (s < 0) { rx = []; break; } rx = rx.slice(s); if (rx[1] !== 0xA5) { rx.shift(); continue; } const len = (rx[6] << 8) | rx[7]; if (rx.length < 10 + len) break;
        const f = rx.slice(2, 10 + len); rx = rx.slice(10 + len); const addr = (f[1] << 16) | (f[2] << 8) | f[3];
        if (f[0] === 0x52) { const n = (f[6] << 8) | f[7]; L.reads.push(n); if (n + 3 > maxReply) continue; const b = flash.subarray(addr - 0x180000, addr - 0x180000 + n), c2 = W.crc16(b); reply([6, ...b, c2 >> 8, c2 & 255]); } } };
      return L; };
    let pts = await W.gpxFetch(bleRadio(80), () => {}, W.BLE_GPX_CHUNK);
    check(W.BLE_GPX_CHUNK === 64 && pts.length === 3 && pts[2].utc === 1797163202, "BLE GPX: module that drops replies over 80 bytes - 64-byte pieces download all points");
    let e = null; try { await W.gpxFetch(bleRadio(80), () => {}, 256); } catch (x) { e = x; }
    check(e && /read failed at 0x180000/.test(e.message), "BLE GPX: the old 256-byte read reproduces 'read failed at 0x180000'");
    const L2 = bleRadio(45); pts = await W.gpxFetch(L2, () => {}, W.BLE_GPX_CHUNK);
    check(pts.length === 3 && L2.reads.includes(32) && L2.reads.filter(x => x === 64).length <= 2, "BLE GPX: a failing 64-byte piece falls back to 32 bytes");
    check(/even in 16-byte pieces\): bring the radio closer, reconnect, or use the cable/.test(tpl) && /link instanceof BleLink \? BLE_GPX_CHUNK : 256/.test(tpl), "clear error text; the cable keeps 256-byte reads"); }

})();

// ---------- v0.42: key guide, target, packet formats, GPX route, altitude profile, controls by screen, offline map card, 10-char zones, comment counter, manual ----------
{ const tgl = W.gridLatLon("JO21AB12CD"), g6 = W.gridLatLon("JO21AB"), g4 = W.gridLatLon("JO21");
  check(g4 && Math.abs(g4.lat - 51.5) < 1e-9 && Math.abs(g4.lon - 5) < 1e-9, "web locator: 4-char centre");
  check(tgl && Math.abs(tgl.lat - g6.lat) < 1.25 / 60 && Math.abs(tgl.lon - g6.lon) < 2.5 / 60 && Math.abs(tgl.lat - (51 + 1 / 24 + 2 * 0.25 / 60 + 3.5 * 0.25 / 60 / 24)) < 1e-9, "web locator: 10-char centre inside its 6-char square");
  check(!W.gridLatLon("JO21AB1") && !W.gridLatLon("JO21AB12C") && !W.gridLatLon("XX00") && !!W.gridLatLon("jo21ab12cd"), "web locator: bad lengths refused, lower case ok");
  check(/ub_from_grid_n\(/.test(ub32) && /edit_open\([^;]*10/.test(ub32) || /10u?, 0\)/.test(ub32), "firmware zone/target editors take 10 characters"); }
check(/Privacy Zones[\s\S]{0,300}4&ndash;10 character Maidenhead/.test(tpl) && !/6-char Maidenhead/.test(tpl), "Privacy Zones card: 4-10 character locator");
check(/Auto-Sun themes[\s\S]{0,400}Bluetooth/.test(tpl), "Auto-Sun card mentions the BLE time/position fallback");
check((W.cfgUiHtml().match(/class="zgrid"/g) || []).length === 4 && (W.cfgUiHtml().match(/maxlength="10" size="12" placeholder/g) || []).length === 4, "a 10-character locator input per privacy zone");
check((W.cfgUiHtml().match(/<label class="wide">Comment/g) || []).length === 4 && W.cmtLeft("abc") === 32 && W.cmtLeft("x".repeat(35)) === 0 && /comment\[36\]/.test(coreh), "comment: wide row with a 35-character live counter (firmware comment[36])");
{ const c = tpl.slice(tpl.indexOf('id="controls"'), tpl.indexOf('id="manual"'));
  check(!/Tracker &rarr; Speedo &rarr; Parking<\/td>/.test(c) && /Tracker &rarr; Speedo &rarr; Parking &rarr; Map &rarr; FM radio &rarr; Tracker/.test(c), "controls: # cycle includes the Map (old 3-screen line removed)");
  check(["<h3>All main screens", "<h3>Parking", "<h3>Map", "<h3>Menu"].every(h => c.includes(h)), "controls card grouped by screen");
  check(/case SC_MAP|map_key/.test(ub32) && /'5'|== 5u|d == 5/.test(ub32) && c.includes("Town labels"), "controls: map key 5 exists in the firmware and the card");
  check(/Goal: Car &rarr; Zone 1 &rarr; Target/.test(c) && /park_home \+ 1u?\) % 3/.test(ub32), "controls: 0 on Parking cycles Car/Zone/Target like the firmware"); }
check(/Offline Map<\/b>[\s\S]{0,700}motorways[\s\S]{0,300}scale bar[\s\S]{0,200}GPX route[\s\S]{0,200}0 back to GPS, 5 labels/.test(tpl) && !/rivers?/i.test(tpl.slice(tpl.indexOf("Offline Map</b>"), tpl.indexOf("Offline Map</b>") + 900)), "Offline Map feature card (no rivers)");
check(W.GPX_SECT === 120 && /UB_GPX_SECT\s+120u/.test(coreh), "GPX download scans 120 sectors like the firmware");
check(W.BS.TARGET === 35 && W.BS.PKTF === 36 && /UB_BS_TARGET = 35, UB_BS_PKTF = 36/.test(coreh), "BLE ids 35 target, 36 packet format");
{ const b = new Uint8Array(32); b.set([74, 79, 50, 49, 65, 66, 49, 50, 67, 68, 0, 2]); const e = W.parseExt(b); check(e && e.tgt === "JO21AB12CD" && e.pkt === 2 && W.EXT_LEN === 32, "extras record parse (target + Mic-E)");
  const prev = { ...W.parseCfg(new Uint8Array(340)), ext: { tgt: "", pkt: 0 } }, now = structuredClone(prev); now.ext.tgt = "JO21AB"; now.ext.pkt = 1;
  const fr = W.cfgFrames(now, prev).map(f => Array.from(f.slice(8, -2))); check(fr.some(d => d[0] === 35 && String.fromCharCode(...d.slice(1)) === "JO21AB") && fr.some(d => d[0] === 36 && d[1] === 1), "remote control writes target + packet format");
  const old = W.parseCfg(new Uint8Array(340)); old.ext = null; const o2 = structuredClone(old); check(!W.cfgFrames(o2, old).map(f => f[8]).some(x => x === 35 || x === 36), "old radio without extras: no extra frames"); }
check(/addr \+ n <= sizeof S \+ sizeof E/.test(ub32) && /BLE_CHUNK 64u/.test(ub32), "C read covers settings + extras (372 bytes), 64-byte chunks");
{ const gx = '<gpx><trk><trkseg>' + Array.from({ length: 5000 }, (_, i) => '<trkpt lat="' + (48 + i * 1e-4).toFixed(5) + '" lon="' + (10 + i * 1e-4).toFixed(5) + '"><ele>500</ele></trkpt>').join("") + '</trkseg></trk><rte><rtept lat="1" lon="2"/></rte></gpx>';
  const pts = W.routePoints(gx); check(pts.length === W.RT_MAX && pts[0][0] === 48 && Math.abs(pts[pts.length - 1][0] - 48.5) < 1e-3, "GPX route: decimated to 3070 points, first/last kept");
  const b = W.routeBytes(pts), dv = new DataView(b.buffer); check(String.fromCharCode(b[0], b[1], b[2], b[3]) === "UBRT" && b[4] === 1 && dv.getUint32(8, true) === 3070 && b.length === 16 + 3070 * 8 && b.length <= W.RT_SIZE && dv.getInt32(16, true) === 48 * 600000, "route bytes: header + int32 lat/lon (1e-4 arcmin)");
  const ch = W.routeChunks(b); check(ch[ch.length - 1][0] === 0 && ch.slice(0, -1).every(([o, d]) => o >= 16 && d.length <= 128 && (o & 255) + d.length <= 256) && ch.reduce((s, [, d]) => s + d.length, 0) === b.length, "route chunks: one page each, header last");
  let thr = 0; try { W.routeBytes([[1, 2]]); } catch (e) { thr = 1; } check(thr, "route of < 2 points refused"); }
check(/cmd == 'P'[\s\S]{0,200}ub_rt_write_ok\(addr, len\) && ub_fl_write\(&FL, UB_RT_BASE \+ addr/.test(ub32) && /cmd == 'E' && len == 0u\) \{ rt_clear\(\)/.test(ub32), "BLE route commands: E erase, P guarded chunk writes");
{ const mr = (ub32.match(/static void map_route\(void\)[\s\S]*?\n\}\n/) || [""])[0], dm = ub32.slice(ub32.indexOf("static void draw_map(int full)"));
  check(/mline\(px, py, x, y, C_BLUE\)/.test(mr) && /C_BG\)/.test(mr) && /pass < 2u/.test(mr), "route drawn as a blue 2 px line over a background-colour casing (distinct from road colours)");
  check(dm.indexOf("map_route();") > dm.indexOf("UB_ML_PLACE") && dm.indexOf("map_route();") < dm.indexOf("map_marker();", dm.indexOf("map_route();")), "route is drawn after all map layers and labels, before the position marker");
  check(/route check: \d+\/\d+ vertices/.test("route check: 58/60 vertices") && /assert hit >= 0\.95/.test(rd("tools", "render", "check_route.py")) && /check_route\.py/.test(rd("tools", "render.sh")), "render pipeline asserts route-coloured pixels at the projected vertices and segment midpoints"); }
check(/MI_RTCLR/.test(ub32) && /"Clear GPX route"/.test(ub32) && /btnRtClr/.test(tpl), "clear route on the radio and on the page");
check(/MI_KEYS, MI_ABOUT/.test(ub32) && /"Key guide"/.test(ub32) && /keys_title\[7\]/.test(ub32), "Key guide directly above About, 7 pages (v0.44: FM radio page)");
{ const FW6 = +((rd("firmware", "wavex", "fonts.h").match(/F0_SML = \{ F0_SML_bits, F0_SML_off, F0_SML_lead, (\d+),/) || [0, 99])[1]); const kp = (ub32.match(/static const KeyRow keys_pg[\s\S]*?static uint32_t keys_pg_i/) || [""])[0]; const labels = [...kp.matchAll(/\{ "([^"]*)", "([^"]*)" \}/g)];
  check(labels.length > 20 && labels.every(m => m[1].length * FW6 <= 62 && m[2].length * FW6 <= 156), "key guide rows fit x 10..230 (small font " + FW6 + " px: key <= 62 px at x 10, text <= 156 px at x 74)"); }
check(/ub_prof_add\(&PR, alt_m\)/.test(ub32) && /rect\(\(int32_t\)gx, \(int32_t\)gy, 90/.test(ub32), "altitude profile sampled + drawn on the Speedo");
check(/MI_PKTF/.test(ub32) && /"Mic-E"/.test(ub32) && /E\.pkt_fmt/.test(uba), "packet format menu option; default uncompressed");
check(/__MANUAL__/.test(tpl) && /id="manual"/.test(html), "user manual section in the flasher");
// ---------- v0.44: FM radio, top knob, packed help texts, size flags ----------
{
    const root = path.join(__dirname, "..");
  const bsh = fs.readFileSync(path.join(root, "firmware/build.sh"), "utf8");
  check(/-ffunction-sections -fdata-sections -fno-inline/.test(bsh) && /--gc-sections/.test(bsh) && /-flto/.test(bsh) && /ota_run calls out of \.ota/.test(bsh), "build: section GC, no-inline, LTO and the .ota self-containment check");
  check(/python3 \.\.\/tools\/mkhelp\.py ub32\.c ub_help\.h/.test(bsh) && fs.existsSync(path.join(root, "firmware/ub_help.h")) && fs.existsSync(path.join(root, "tools/mkhelp.py")), "help texts packed by tools/mkhelp.py at every build");
  check(/#ifdef UB_HOST[^\n]*\nstatic const char \*const mi_help\[MI_N\]\[2\]/.test(ub32) && /#ifdef UB_HOST\nstatic const char \*const cat_help/.test(ub32) && /#ifdef UB_HOST\ntypedef struct \{ const char \*k, \*t; \} KeyRow;/.test(ub32), "readable help tables kept for host tests only");
  check(!/#chip |"#ub "|say\("UV-Beacon32 "/.test(ub32), "debug serial lines removed");
  check(!/32,640|32 640|32640/.test(ub32 + readme + html), "no stale 32,640 GPX point count");
  check(/"GPX log \(30,600 points\)\."/.test(ub32), "GPX help says 30,600 points");
  const h = fs.readFileSync(path.join(root, "firmware/ub_help.h"), "utf8");
  const hn = +(/#define HZ_N (\d+)u/.exec(h) || [0, 0])[1];
  const nmi = (ub32.match(/static const char \*const mi_help\[MI_N\]\[2\] = \{([\s\S]*?)\n\};/) || ["", ""])[1].match(/"(?:[^"\\]|\\.)*"/g).length;
  check(hn > nmi && nmi % 2 === 0, "packed table holds menu help, category help and key guide (" + hn + " strings)");
  check(/MI_UNITS, MI_KNOB,/.test(ub32) && /"Knob"/.test(ub32) && /k \? "Off" : "Screens"/.test(ub32) && /knob_off, pad\[1\]/.test(coreh), "menu: Knob Screens/Off, stored in a former pad byte");
  check(/uint16_t fm_f, fm_pre\[4\]; \} UbExtra;/.test(coreh), "FM frequency + 4 presets in the extras record (32 bytes kept)");
  check(/make_input_pullup\(GPIOC, 8\); make_input_pullup\(GPIOC, 9\)/.test(ub32) && /knob_poll\(\);\n\s*if \(knob_turned\)/.test(ub32), "knob: PC8/PC9 pull-ups, polled in the main loop");
  check(/if \(S\.knob_off \|\| S\.keylock\) return;/.test(ub32) && /if \(bl_dark\) \{ bl_dark = 0; bl_on\(\); redraw\(1\); return; \}/.test(ub32), "knob ignored when locked, only wakes a dark screen");
  check(/static uint32_t do_beacon\(uint32_t manual\)[^\n]*\n\{\n\s*uint32_t fm = fm_run, ok;\n\s*if \(fm\) fm_pause\(\);\n\s*ok = beacon_go\(manual\);\n\s*if \(fm\) \{ rf_sleep\(\); fm_resume\(\); \}/.test(uba), "beacon: FM muted, audio switched to the radio chip for CSMA + TX, restored after");
  check(/ota_prep\(\); bput\(0x06\); ota_start/.test(ub32) && /static void ota_prep\(void\) \{ if \(fm_run\) fm_off\(\);/.test(ub32), "BLE update leaves FM first");
  check(/fm_run && batt && batt_dv\(\) < S\.lowbatt_dv\) \{ fm_off\(\);/.test(ub32), "low battery turns FM off");
  check(/f >= 875u && f <= 1080u/.test(ub32) && /f >= 1080u \? 875u : f \+ 1u/.test(ub32), "FM 87.5-108.0 MHz, wraps at the ends");
  check(/"KEYS: FM RADIO"/.test(ub32) && /\{ "\* \* 1-4", "store preset" \}/.test(ub32), "key guide FM page");
  check(/New in 0\.44/.test(readme) && /FM radio/.test(readme) && /knob/i.test(readme), "README: New in 0.44, FM and knob");
  check(/<h3>FM radio<\/h3>/.test(tpl) && /Top knob/.test(tpl) && /FM radio/.test(html), "flasher: FM controls and knob documented");
  for (const [f, t] of [["fm", "FM radio"], ["keys_fm", "Key guide: FM radio"], ["menu_knob", "Menu: Knob setting"]]) check(fs.existsSync(path.join(root, "docs/shots/" + f + ".png")) && html.includes('<img alt="' + t + '" src="data:image/png;base64,'), "screenshot " + f + ".png in the manual");
}

// ---------- v0.45: page layout, zones, manual, FM resume, filters ----------
{
  check(!/macbook/i.test(tpl + readme + html), "no 'MacBook' wording on the page or in the README");
  check(/A computer \(Mac or PC\) with Chrome or Edge/.test(tpl), "flash step says computer (Mac or PC), Chrome or Edge");
  const steps = [...tpl.matchAll(/<h2>(\d) &middot; ([^<]+)<\/h2>/g)].map(m => +m[1]);
  check(steps.join() === "1,2,3,4,5,6,7,8", "numbered steps 1-8, continuous and in page order (" + steps.join() + ")");
  check(tpl.indexOf('id="tab-flash"') < tpl.indexOf("2 &middot; Flash over the cable") && tpl.indexOf('id="tab-data"') < tpl.indexOf("6 &middot; Download the GPX track over the cable"), "GPX download moved into the Data & GPX tab");
  check(["overview", "flash", "setup", "data", "manual"].every(t => tpl.includes('data-tab="' + t + '"') && tpl.includes('id="tab-' + t + '"')) && /\.tab:not\(\.on\)\{display:none\}/.test(tpl) && /max-width:1600px/.test(tpl), "tabs Overview / Flash / Setup / Data & GPX / Manual, full width");
  const ov = tpl.slice(tpl.indexOf('id="tab-overview"'), tpl.indexOf('id="tab-flash"'));
  check(/New in 0\.48\.0/.test(ov) && /Corner beacons/.test(ov) && /Calibrated TX power/.test(ov) && /Back to Car: clear the Car spot/.test(ov) && /since the last public release v0\.45/.test(ov) && !/New in 0\.47/.test(ov), "overview: New in 0.48.0 box (since v0.45: corners, TX power, Car spot)");
  const nf = (ov.slice(ov.indexOf("What it does")).match(/<div class="feat">/g) || []).length;
  check(nf === 12 && /grid4\{|\.grid3,\.grid4\{/.test(tpl) && /\.feat p,\.feat li\{[^}]*font-style:normal/.test(tpl), "12 feature cards (divides into 1-4 columns, no orphans), one text style");
  check(/<div class="card man" id="screens">/.test(html) && /Screen 3 - Back to Car \/ Home \/ Target/.test(html) && /<div class="card man" id="menuref">/.test(html), "manual: every screen and the generated menu reference on the page");
  const mref = (html.match(/<div class="card man" id="menuref">[\s\S]*?<\/div>/) || [""])[0];
  check((mref.match(/<tr>/g) || []).length === 62 && /Knob/.test(mref) && /Factory reset/.test(mref), "menu reference lists all 62 entries");
  check(/## Contents/.test(readme) && /## User manual/.test(readme) && /### Menu reference/.test(readme) && /#### Screen 3 - Back to Car/.test(readme) && /New in 0\.48\.0/.test(readme) && /New in 0\.47/.test(readme) && /New in 0\.46/.test(readme) && /New in 0\.45/.test(readme), "README: contents, manual, menu reference, New in 0.47 + 0.46 + 0.45");
  check(W.latLonGrid(51.0625, 4.0417).startsWith("JO21AB") && W.latLonGrid(51.0625, 4.0417).length === 10, "web 10-char locator");
  { let bad = 0; for (let k = 0; k < 100; k++) { const g = W.latLonGrid(-60 + k * 1.1, -170 + k * 3.3), c = W.gridLatLon(g); if (!c || W.latLonGrid(c.lat, c.lon) !== g) bad++; } check(bad === 0, "web grid10 round trip (" + bad + " bad)"); }
  check(!!W.gridToLatLon("JO21AB12CD") && !!W.gridToLatLon("JO21AB12") && !!W.gridToLatLon("JO21"), "manual position accepts 4/6/8/10 characters");
  check(/e\.value = z && z\.set \? latLonGrid\(/.test(tpl) && /class="zclr"/.test(tpl) && /position cleared - press Save to radio/.test(tpl), "web: zone locator prefilled, Clear position button");
  check(/if \(!ed_n\) \{ z->set = 0; z->lat = z->lon = 0; note\("Position cleared"\); \}/.test(ub32) && /ub_to_grid10\(z->lat, z->lon, b\); edit_open\(i, b, 10, 0\)/.test(ub32), "radio: zone editor prefilled with 10 chars, empty clears");
  check(/static void fm_resume\(void\) \{ delay_ms\(30\); fm_on\(\); \}/.test(ub32), "FM resume = full re-init");
  check(/SR - 22 - 8 \* \(int32_t\)slen\(L\), SY \+ 2, "FM"/.test(ub32) && /degmark\(168/.test(ub32), "status bar: gap between FM and voltage");
  check(/lput\(0, "BACK: screen off, FM plays"\)/.test(ub32) && !/knob\/#: screens  OK: menu/.test(ub32), "FM screen: no duplicate OK/# help line");
  check(/kmh10 >= 30u \|\| \(kmh10 >= 15u && d >= 60u\)/.test(core) && /UB_ALT_HYST/.test(core) && /ub_alt_smooth\(&alt_f16, alt_m\)/.test(ub32), "distance jitter filter and smoothed height with 10 m hysteresis");
}

// ---------- SSID meanings, symbol picker, profile grid (web only, v0.45 follow-up) ----------
{
  const ui = W.cfgUiHtml();
  check(/<option value="7">7 \u2013 handheld \/ portable<\/option>/.test(ui) && /<option value="9">9 \u2013 primary mobile<\/option>/.test(ui) && /<option value="0">0 \u2013 primary \/ fixed station<\/option>/.test(ui) && /<option value="15">15 \u2013 generic additional<\/option>/.test(ui), "SSID drop-down shows each SSID with its APRS meaning");
  check((ui.match(/<option value="\d+">\d+ \u2013 /g) || []).length === 64, "16 SSID options with meanings in each of the 4 profiles");
  check((ui.match(/7 suits a handheld \/ portable and 9 a car/g) || []).length === 1 && /SSID recommendations \(aprs.org\)/.test(ui), "SSID help line");
  check((ui.match(/class="sympick"/g) || []).length === 4 && (ui.match(/class="symopt"/g) || []).length === 48 && (ui.match(/class="symico si\d+"/g) || []).length === 48, "symbol picker: 12 pictogram buttons per profile");
  check(/<span>Car <code>\/&gt;<\/code><\/span>|<span>Car <code>\/>/.test(ui) && /Portable/.test(ui) && /<option value="\/b">Bicycle/.test(ui), "symbol picker shows pictogram + name + code");
  check((html.match(/\.si\d+\{background-image:url\(data:image\/png;base64,/g) || []).length === 12 && !/__SYMCSS__/.test(html), "12 symbol icons embedded once each (inline, single file)");
  const pf = W.cfgFields().filter(f => f.k.startsWith("profiles.0.")).map(f => f.k.split(".")[2]);
  check(pf.join() === "name,ssid,sym,power,radius,comment" && W.cfgFields().find(f => f.k === "profiles.0.comment").wide === 1 && W.cfgFields().find(f => f.k === "profiles.0.sym").t === "sym", "profile grid order: name, SSID, symbol, power, radius, comment last (" + pf.join() + ")");
  check(/details\.sub>\.cfgrid label\.wide\{grid-column:1\/-1/.test(tpl), "wide rows (symbol, comment) span the card width");
  check(/id="ssidhelp"/.test(html) && /### SSID and APRS symbol/.test(readme) && /OH7LZB/.test(readme.slice(readme.indexOf("### SSID and APRS symbol"))), "Manual tab and README explain SSID and symbols with attribution");
}
// ---------- v0.46: corner hold-off + Off, TX power steps, clear the Car spot ----------
{
  check(/#define UB_CORNER_MIN_S 8u/.test(coreh) && /wait = el < c->min_iv_s/.test(core) && /\(!wait \|\| el >= UB_CORNER_MIN_S\)/.test(core) && /if \(wait\) return UB_B_WAIT;/.test(core), "core: corners use their own 8 s hold-off, distance keeps min_iv_s");
  check(/\{ k: "cdeg", lab: "Corner angle", t: "sel", o: \[\[0, "Off"\], \[20, "20 deg"\], \[30, "30 deg"\], \[45, "45 deg"\], \[60, "60 deg"\]\], bs: BS\.CDEG \}/.test(tpl) && /CDEG: 22/.test(tpl), "web: Corner angle Off / 20 / 30 / 45 / 60 sent with BLE W id 22");
  check(/static const uint8_t corner_tab\[5\] = \{ 0, 20, 30, 45, 60 \};/.test(ub32) && /else a = lput\(0, "Off"\)/.test(ub32), "radio: Corner angle Off first in the option list");
  check(/Off = no turns/.test(ub32) && /8 s after/.test(ub32), "radio: corner help mentions 8 s and Off");
  const fw = fs.readFileSync(__dirname + "/../firmware/ub32_a.h", "utf8");
  check(/if \(step == 1u\) return \(\(lo \* 13u \/ 20u\) << 8\) \| 0xD7u;/.test(fw) && /if \(step == 3u\) return \(\(\(lo \+ pa_bias\(f, 1\)\) >> 1\) << 8\) \| 0xD7u;/.test(fw), "TX power: 0.4W = 13/20 Low bias (v0.48.0), 6.4W = (Low+Mid)/2, gain byte 0xD7");
  check(/return \(pa_bias\(f, 2\) << 8\) \| 0xFFu;/.test(fw) && !/0x57u;|0x97u;/.test(fw.slice(fw.indexOf("static uint32_t pa_reg"), fw.indexOf("static uint32_t tx_band_ok"))), "TX power: Max unchanged, old reduced-gain bytes 0x57/0x97 gone");
  check(/#define UB_VER "0\.48\.0"/.test(fw), "firmware version 0.48.0");
  check(/if \(k == K_DOWN && scr == SC_PARK && !park_home && ST\.park_set\)/.test(ub32) && /ST\.park_set = 0; ST\.park_lat = ST\.park_lon = 0; save_stats\(\); note\("Car spot cleared"\); redraw\(1\);/.test(ub32), "radio: DOWN twice on Back to Car clears the Car spot");
  check(/\{ "DOWN x2", "clear Car spot" \}/.test(ub32), "key guide: Back to Car page lists DOWN x2");
  check(/Down twice: <b>clear the saved Car spot<\/b>/.test(tpl) && /Down twice clears the saved parking spot/.test(html) && /Down twice clears the saved parking spot/.test(readme), "page Controls, manual and README explain clearing the Car spot");
  check(/New in 0\.46/.test(readme) && /8 s/.test(readme) && /0xD7/.test(readme), "README: New in 0.46 with corner and power details");
  { const rl = new RegExp(["J", "N5", "8K", "G"].join(""), "i"); check(!rl.test(tpl + html + readme + ub32 + core + coreh + fw + tcore), "no real locator anywhere (v0.46)"); }
  check(/--icf=safe/.test(fs.readFileSync(__dirname + "/../firmware/build.sh", "utf8")), "build: identical code folding (safe)");
  check(W.FW.len <= 77824 && bin.length <= 77824, "firmware <= 77,824 bytes: map budget stays 45,056 (" + bin.length + ")");
}
// ---------- v0.47: TX power 0.1W / 0.4W / 1.6W, clear hint on Back to Car ----------
{
  const fw = uba;
  check(/if \(step == 0u\) return \(\(lo \* 9u \/ 16u\) << 8\) \| 0xD7u;/.test(fw), "TX power 0.1W = Low*9/16 | 0xD7");
  check(/if \(step == 1u\) return \(\(lo \* 13u \/ 20u\) << 8\) \| 0xD7u;/.test(fw), "TX power 0.4W = Low*13/20 | 0xD7");
  check(/if \(step == 2u\) return \(\(lo \* 4u \/ 5u\) << 8\) \| 0xD7u;/.test(fw), "TX power 1.6W = Low*4/5 | 0xD7");
  check(/if \(step == 3u\) return \(\(\(lo \+ pa_bias\(f, 1\)\) >> 1\) << 8\) \| 0xD7u;/.test(fw) && /return \(pa_bias\(f, 2\) << 8\) \| 0xFFu;/.test(fw), "TX power 6.4W and Max unchanged since 0.46");
  check(/#define UB_VER "0\.48\.0"/.test(fw) && /#define UB_VER_MIN 48u/.test(fw), "firmware version 0.48.0, V reply minor 48");
  check(/if \(!park_home && ST\.park_set\) \{ uint32_t a1 = lput\(0, "P2:park 0:goal DOWNx2:Clr"\)/.test(ub32) && /else lput\(0, "P2:park  0:Car\/Zone\/Target"\)/.test(ub32), "Back to Car: clear hint only with goal Car and a saved spot");
  check("P2:park 0:goal DOWNx2:Clr".length <= 27 && "P2:park  0:Car/Zone/Target".length <= 27, "Back to Car key line fits the 27-character safe width");
  check(/DOWNx2:Clr/.test(html) && /DOWNx2:Clr/.test(readme) && /New in 0\.47/.test(readme), "manual/page and README document the clear hint, New in 0.47");
  check(bin.length <= 77824, "v0.47 firmware <= 77,824 bytes (" + bin.length + ")");
}
// ---------- v0.48.0: three-part version, 0.4W = Low*13/20 ----------
{
  check(/#define UB_VER "0\.48\.0"/.test(uba) && /Version 0\.48\.0/.test(readme) && html.includes("Version <b>0.48.0</b>"), "version 0.48.0 in firmware, README and page");
  check(/put\(UB_VER_MAJ\); put\(UB_VER_MIN\);/.test(ub32) && /bput\(UB_VER_MAJ\); bput\(UB_VER_MIN\);/.test(ub32), "cable/BLE V reply unchanged: major + minor bytes (0.48)");
  check(/"About v" UB_VER/.test(ub32) && ("About v0.48.0").length < 19 && ("UV-Beacon32 v0.48.0").length <= 20 && ("APRS tracker v0.48.0").length <= 24, "longer version string fits the About menu row (19 cols) and the About / splash lines");
  check(/New in 0\.48\.0/.test(readme) && /13\/20/.test(readme), "README: New in 0.48.0 with 13/20");
  check(bin.length <= 77824, "v0.48.0 firmware <= 77,824 bytes (" + bin.length + ")");
}
asyncTests.then(() => { console.log(n + " web checks, " + fails + " failed"); process.exit(fails ? 1 : 0); }, e => { 
console.log("FAIL async", e); process.exit(1); });
