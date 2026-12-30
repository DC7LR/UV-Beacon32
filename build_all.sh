#!/bin/sh
# Builds the firmware, runs the host tests and writes index.html with the image embedded.
set -e
[ "${UV_FIXED_GEO:-0}" = 0 ] || { echo "v0.52.3 release-candidate build requires UV_FIXED_GEO=0"; exit 1; }
export UV_FIXED_GEO=0
cd "$(dirname "$0")"
# original CC0-1.0 APRS symbol sprites + flasher icons (committed outputs; regenerated when Pillow/numpy are available)
python3 -c "import PIL, numpy" 2>/dev/null && python3 tools/mkicons.py || echo "mkicons: Pillow/numpy missing, using committed firmware/ub_icons.h"
sh firmware/build.sh
# offline map packs (UBM3) sized for the free flash behind this firmware (regenerated only when that changes)
if [ "${UV_REGENERATE_MAPS:-0}" = 1 ]; then
  MAPPY=/workspace/map-research/.venv/bin/python; [ -x "$MAPPY" ] || MAPPY=python3
  "$MAPPY" tools/mkmaps.py mapdata/packs "$(wc -c < bin/uv-beacon32-de.bin)"
fi
python3 tools/keepmaps.py mapdata/packs bin/uv-beacon32-en.bin bin/uv-beacon32-de.bin
( cd tests && cc -O2 -Wall -Wextra -Werror -o test_core test_core.c ../firmware/core/ub_core.c -lm && ./test_core && python3 check_aprslib.py )
# v0.43 UI regression tests: the real menu/editor code on the PC (ST7789 emulator), keys via on_key()
python3 tools/render/prep.py >/dev/null
for lang in en de; do
  defs=""
  [ "$lang" = de ] && defs="-DUB_LANG_DE=1"
  cc -O1 -w -no-pie -fno-pic -fno-builtin -DUB_HOST $defs -Itools/hostsrc -Itools/hostsrc/core -Itools/hostsrc/wavex -Itests/ui -o tests/ui/test_ui_$lang tests/ui/test_ui.c tools/hostsrc/core/ub_core.c -lm -Wl,--defsym=__map_start=0x08014000 -Wl,--defsym=__ota_start=0x08030000 -Wl,--defsym=__ota_end=0x08030100
  tests/ui/test_ui_$lang
done
[ -x tools/render.sh ] && sh tools/render.sh || echo "render: skipped"
python3 tools/mkmanual.py   # v0.45: screens + menu reference for the page and the README
python3 - <<'PY'
import base64, re
img = open("bin/uv-beacon32-en.bin", "rb").read()
img_de = open("bin/uv-beacon32-de.bin", "rb").read()
def crc16(b):
    c = 0
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c
ver = re.search(r'#define UB_VER "([^"]+)"', open("firmware/ub32_a.h").read()).group(1)
import json
man = json.load(open("mapdata/packs/manifest.json"))
for p in man["packs"]: p["b64"] = base64.b64encode(open("mapdata/packs/" + p["file"], "rb").read()).decode()
t = open("web/index.template.html").read()
sy = json.load(open("web/aprs_symbols.json"))
import html as H
t = t.replace("__GPL_LICENSE__", H.escape(open("LICENSE").read()))
import os
SHOTS = [("tracker", "Tracker", "GPS status, locator, compass rose with course, APRS symbol and the last beacon. Keys: # next screen, * theme (hold: key lock), P1 profile, P2 statistics, OK menu, PTT beacon, Back screen off."),
         ("speedo", "Speedo with altitude profile", "Big speed, trip, moving time, altitude with the last ~29 min profile (20 s per bar), clock, sunrise/sunset."),
         ("park", "Parking / Back to Car", "Arrow and distance to the saved car position. P2 saves the parking spot (GPS fix needed); Down twice clears it; 0 switches the goal Car - Zone 1 - Target."),
         ("target", "Target", "Same arrow and distance to the Maidenhead locator from Menu - TOOLS & DATA - Target locator (4-10 characters)."),
         ("map", "Offline Map", "Up/Down zoom, P1/P2 previous/next state, 2/4/6/8 pan, 0 back to GPS, 5 labels; blue line = uploaded GPX route."),
         ("fm", "FM radio", "FM broadcast radio (87.5-108 MHz): 0 on/off, Up/Down 0.1 MHz, P1/P2 seek, type 945 = 94.5 or 1035 = 103.5, * 1-4 recall preset, * * 1-4 store. Keeps playing on the other screens (FM in the status bar); muted while a beacon goes out."),
         ("menu", "Menu", "Up/Down select, OK open, P1/P2 change the value, Back up one level (saves on exit). Two help lines under every item."),
         ("keys", "Key guide", "Menu - TOOLS & DATA - Key guide: one page per screen; Down/P2/# next page, Up/P1 previous, Back/OK exit."),
         ("keys_fm", "Key guide: FM radio", "Page 6 of 7 of the key guide: every key of the FM screen."),
         ("menu_knob", "Menu: Knob setting", "DISPLAY & THEME - Knob: Screens (default; turning the top knob switches screens like #, and moves through lists) or Off.")]
mhtml = ""
SHOTS_DE = {
    'Tracker': ('Tracker', 'GPS-Status, Locator, Kompassrose mit Kurs, APRS-Symbol und letzte Bake. Tasten: # nächster Bildschirm, * Farbschema (halten: Tastensperre), P1 Profil, P2 Statistik, OK Menü, PTT Bake, Back Display aus.'),
    'Speedo with altitude profile': ('Tacho mit Höhenprofil', 'Große Geschwindigkeit, Tagesstrecke, Bewegungszeit, Höhe mit Profil der letzten ~29 Min. (20 s je Balken), Uhr, Sonnenauf-/untergang.'),
    'Parking / Back to Car': ('Parkplatz / Zurück zum Auto', 'Pfeil und Entfernung zur gespeicherten Position. P2 speichert den Parkplatz (GPS-Fix nötig); zweimal Runter löscht ihn; 0 wechselt Auto – Zone 1 – Ziel.'),
    'Target': ('Ziel', 'Pfeil und Entfernung zum Maidenhead-Locator aus Menü – TOOLS &amp; DATA – Target (4–10 Zeichen).'),
    'Offline Map': ('Offline-Karte', 'Hoch/Runter Zoom, P1/P2 vorheriges/nächstes Bundesland, 2/4/6/8 verschieben, 0 zurück zum GPS, 5 Ortsnamen; blaue Linie = hochgeladene GPX-Route.'),
    'FM radio': ('UKW-Radio', 'UKW-Rundfunk (87,5–108 MHz): 0 ein/aus, Hoch/Runter 0,1 MHz, P1/P2 Suchlauf, 945 = 94,5 oder 1035 = 103,5 tippen, * 1–4 Speicher abrufen, * * 1–4 speichern. Spielt auf anderen Bildschirmen weiter; während einer Bake stumm.'),
    'Menu': ('Menü', 'Hoch/Runter wählen, OK öffnen, P1/P2 Wert ändern, Back eine Ebene zurück (speichert beim Verlassen). Zwei Hilfezeilen unter jedem Eintrag.'),
    'Key guide': ('Tastenübersicht', 'Menü – TOOLS &amp; DATA – Key guide: eine Seite pro Bildschirm; Runter/P2/# weiter, Hoch/P1 zurück, Back/OK beenden.'),
    'Key guide: FM radio': ('Tastenübersicht: UKW-Radio', 'Seite 6 von 7 der Tastenübersicht: alle Tasten des UKW-Bildschirms.'),
    'Menu: Knob setting': ('Menü: Drehknopf', 'DISPLAY &amp; THEME – Knob: Bildschirme wechseln (Standard; Drehen wie #, in Listen Hoch/Runter) oder Aus.'),
}
for f, ti, tx in SHOTS:
    fp = "docs/shots/%s.png" % f
    if os.path.exists(fp):
        dti, dtx = SHOTS_DE[ti]
        mhtml += '<div class="shot"><img alt="%s" src="data:image/png;base64,%s"><div><div class="leg-en"><h3>%s</h3><p class="dim">%s</p></div><div class="leg-de"><h3>%s</h3><p class="dim">%s</p></div></div></div>' % (ti, base64.b64encode(open(fp, "rb").read()).decode(), H.escape(ti, quote=False), H.escape(tx, quote=False), dti, dtx)
t = t.replace("__SCREENS__", open("web/manual_screens.html").read()).replace("__MENUREF__", open("web/manual_menu.html").read())   # v0.45: tools/mkmanual.py
t = t.replace("__MANUAL__", mhtml or '<p class="dim">(screenshots not rendered in this build)</p>')
# symbol picker: each 48 px icon once, as a CSS background (v0.45 follow-up)
t = t.replace("__SYMCSS__", "\n".join(".si%d{background-image:url(%s)}" % (i, e["png"]) for i, e in enumerate(sy["symbols"])))
SYM_DE = {"Car": "Auto", "Van": "Transporter", "Truck": "LKW", "Pickup": "Pickup", "Motorcycle": "Motorrad", "Bicycle": "Fahrrad", "Jogger": "Jogger", "RV/Camper": "Wohnmobil", "Boat": "Boot", "Balloon": "Ballon", "House": "Haus", "Portable": "Portabel"}
assert all(e["name"] in SYM_DE for e in sy["symbols"])
t = t.replace("__SYMS__", "".join('<div class="feat sym" style="text-align:center"><img src="%s" width="48" height="48" alt="APRS %s"><br><b><span class="leg-en">%s</span><span class="leg-de">%s</span></b> <code>%s</code></div>' % (e["png"], H.escape(e["name"]), H.escape(e["name"]), H.escape(SYM_DE[e["name"]]), H.escape(e["code"])) for e in sy["symbols"]))
t = t.replace("__MAPS__", json.dumps({"free": man["free"], "attribution": man["attribution"], "packs": man["packs"]}, separators=(",", ":")))
t = t.replace("__B64__", base64.b64encode(img).decode()).replace("__LEN__", str(len(img))).replace("__CRC__", "0x%04X" % crc16(img)).replace("__B64_DE__", base64.b64encode(img_de).decode()).replace("__LEN_DE__", str(len(img_de))).replace("__CRC_DE__", "0x%04X" % crc16(img_de)).replace("__VER__", ver)
open("index.html", "w").write(t)
print("index.html: image %d bytes, CRC 0x%04X, %d map packs, %d bytes" % (len(img), crc16(img), len(man["packs"]), len(t)))
PY
node tests/test_web.js
