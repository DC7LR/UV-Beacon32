#!/usr/bin/env python3
"""UV-Beacon32 v0.48.0: the user manual (screens + full menu reference) for the flasher page and the README.

Screens are described here once; the menu reference is read from firmware/ub32.c (group order from mnav,
labels from mi_lab, the two help lines from mi_help), so it always matches the radio.
  python3 tools/mkmanual.py            -> web/manual_screens.html, web/manual_menu.html, README sections between markers"""
import re, os, html
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
src = open(os.path.join(root, 'firmware', 'ub32.c')).read()

SCREENS = [
 ("Status bar (top of Tracker, Speedo, Back to Car, Map, FM)", [
  "Left: your callsign-SSID (NO CALL in orange until you set one), or the screen's name.",
  "Bluetooth icon: grey = off, accent colour = on and waiting, blue = linked to the page.",
  "GPS icon and satellite count: green = position fix, orange = searching, grey = GPS paused (eco mode, quiet zone or Bluetooth on).",
  "Small compass and heading in degrees (grey while standing still).",
  "Green FM when the FM radio is playing; battery voltage on the right (red below the Low batt limit)."]),
 ("Screen 1 - Tracker", [
  "Status line (what the tracker is doing, e.g. LOW BATT) and the satellites in use.",
  "LOCATOR: your 6-character Maidenhead locator. Without a fix it shows LAST LOCATOR (last GPS position) or LOCATOR (BT) (position sent by the page).",
  "HEADING: course in degrees with the 16-point direction (N, NNE ...), speed, and the compass rose that turns with your course.",
  "Your APRS symbol, the position, altitude and the APRS frequency in use.",
  "Beacons sent and how many minutes ago the last one went out; trip distance. P2 opens the statistics."]),
 ("Screen 2 - Speedo", [
  "Big speed in km/h or mph (Menu - Units).",
  "TRIP distance, ALT with a bar profile of the last ~29 minutes (one bar every 20 s), TIME, sunrise and sunset for your position, DIR (direction of travel)."]),
 ("Screen 3 - Back to Car / Home / Target (Parking)", [
  "Key 0 switches the goal: Car -> Zone 1 (Home) -> Target. The status bar says TO CAR, TO HOME or TO TARGET.",
  "Car: P2 saves your current position as the parking spot (needs a GPS fix). Without a saved spot the screen says No parking saved - P2: Set Parking here.",
  "Car: Down twice clears the saved parking spot (the first press shows DOWN again: clear Car, any other key cancels; then Car spot cleared). While a spot is saved and the goal is Car, the key line shows P2:park 0:goal DOWNx2:Clr.",
  "Home: the centre of privacy zone 1 (set it in Menu - PRIVACY ZONES). Not set: Zone 1 not set.",
  "Target: any 4-10 character locator from Menu - TOOLS & DATA - Target (or the page). It shows TARGET and the locator; not set: No target set.",
  "The arrow points to the goal and the distance is shown below it. While you move, the arrow is relative to your direction of travel (arrow = ahead); standing still it is north-up (N up).",
  "The goal's locator is shown in the middle; Bearing gives the direction in degrees. Waiting for GPS fix until the GPS has a position."]),
 ("Screen 4 - Offline Map", [
  "Your position with a breadcrumb trail and a scale bar on the map you flashed (Germany overview or 1-4 German federal states).",
  "UP/DOWN zoom, P1/P2 previous/next map, 2/8 pan north/south, 4/6 pan west/east, 0 back to your GPS position (follow), 5 town labels on/off.",
  "An uploaded GPX route is drawn as a blue line with a black outline. Without a map, P1/P2 work as on the Tracker."]),
 ("Screen 5 - FM radio", [
  "Big frequency in MHz, signal bar, ON/OFF state, the four presets (the current one highlighted).",
  "0 on/off; UP/DOWN 0.1 MHz (hold to repeat; 108.0 wraps to 87.5); P1/P2 seek down/up (any key stops a seek).",
  "Type a frequency: 945 = 94.5 MHz, 1035 = 103.5 MHz (start with 8, 9 or 1; BACK cancels).",
  "* then 1-4 recalls a preset; * * then 1-4 stores the current frequency. Frequency and presets survive power-off.",
  "FM keeps playing on the other screens until you press 0 here. It is muted while a beacon goes out and comes back by itself; it switches off for a Bluetooth update and at low battery. Volume = the volume knob."]),
 ("Statistics (P2 on the main screens)", [
  "TOTAL: odometer and all beacons ever sent - never reset.",
  "CURRENT TRIP (day counter): distance, max and average speed, altitude range, Up/Down (height gained and lost: smoothed GPS height, counted in steps of 10 m), beacons, moving and active time, locator, stored track points.",
  "0 or OK twice resets the current trip; odometer and totals stay. Menu - Save+reset trip stores it in the trip history first."]),
 ("Menu, editors and key guide", [
  "OK opens the menu: six groups; UP/DOWN choose (hold to repeat), OK opens, P1/P2 change a value directly, BACK goes up and saves on leaving.",
  "Lists open a value page: UP/DOWN choose, OK sets, BACK keeps the old value.",
  "Text editors use multi-tap (2 = ABC2 ...; 1 = - . 1; 0 = space/0), UP/DOWN delete, OK saves, BACK cancels. Number editors: digits, * = '.', P1 = '-', P2 = ','.",
  "Zone locator editors open with the current 10-character locator; delete it and press OK on the empty field to clear the zone position.",
  "Key guide (TOOLS & DATA): one page per screen with every key; UP/DOWN or P1/P2 or # page through it."]),
]

def menu_rows(de=False):
    lh = open("firmware/ub_lang.h").read().split("#else", 1)[0 if de else 1]
    lmap = dict(re.findall(r'#define\s+(L_[A-Z0-9_]+)\s+"((?:[^"\\]|\\.)*)"', lh))
    def expand_l(s): return re.sub(r'\b(L_[A-Z0-9_]+)\b', lambda m: '"%s"' % lmap.get(m.group(1), m.group(1)), s)
    def table(marker):
        a=src.index(marker)
        if de: a=src.index(marker,a+len(marker))
        return src[a:src.index('};',a)].split('=',1)[1]
    def decode(s):
        def conv(m): return "äöüÄÖÜß"[int(m[1],8)-128] if m[1] else "äöüÄÖÜß"[int(m[2],16)-128]
        return re.sub(r'\\([2][0-7]{2})|\\x(8[0-6])', conv, s)
    def strs(s): return [decode(x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', s)]
    en = re.search(r'enum \{ (MI_PROF[\s\S]*?) MI_N \};', src).group(1)
    names = [x.strip() for x in en.replace('\n', ' ').split(',') if x.strip()]
    lab = strs(expand_l(table('static const char *const mi_lab[MI_N] = {')))
    hs = strs(table('static const char *const mi_help[MI_N][2] = {'))
    grp = strs(expand_l(re.search(r'grp_nm\[6\] = \{([^}]*)\}', src).group(1)))
    nav = re.search(r'static const uint8_t mnav\[\] = \{([\s\S]*?)\};', src).group(1)
    toks = re.findall(r'MH\((\d)\)|(MI_[A-Z0-9]+)', nav)
    assert len(names) == len(lab) == len(hs) // 2, (len(names), len(lab), len(hs))
    out = []
    for g, n in toks:
        if g: out.append((grp[int(g)], [])); continue
        i = names.index(n); l = lab[i]
        if n == 'MI_ABOUT': l = ('Info v' if de else 'About v') + re.search(r'#define UB_VER "([^"]+)"', open('firmware/ub32_a.h').read())[1]
        m = re.match(r'MI_Z(\d)(R|GPS|GRID|LL|N)$', n)
        if m and l.startswith(' '): l = 'Zone %s%s' % (m.group(1), {' rad.': ' radius', ' set GPS': ': set from GPS', ' grid': ' locator', ' lat,lon': ' lat,lon'}.get(l, l))
        h = (hs[2 * i] + ' ' + hs[2 * i + 1]).strip()
        if n == 'MI_ALT' and not de: h = 'Send the altitude in the beacon (feet in the packet, as APRS requires).'
        out[-1][1].append((l.strip(), h))
    return out
lab_fix = None
try:
    lab_src = src[src.index('static const char *const mi_lab[MI_N] = {'):]
    lab_src = lab_src[:lab_src.index('};')]
except ValueError: pass

def screens_html():
    o = ['<div class="card man" id="screens"><h2>Screens in detail</h2>']
    for t, items in SCREENS:
        o.append('<h3>%s</h3><ul>%s</ul>' % (html.escape(t), ''.join('<li>%s</li>' % html.escape(x) for x in items)))
    o.append('</div>')
    return '\n'.join(o)
def menu_html(rows, rows_de):
    o = ['<div class="card man" id="menuref"><h2><span class="leg-en">Every menu entry</span><span class="leg-de">Jeder Men&uuml;eintrag</span></h2><p class="dim"><span class="leg-en">Generated from the firmware: the same labels and help lines the radio shows.</span><span class="leg-de">Aus der Firmware erzeugt: dieselben Bezeichnungen und Hilfszeilen, die das Funkger&auml;t anzeigt.</span></p>']
    for lang, group in [('en',rows),('de',rows_de)]:
        o.append('<div class="leg-%s">' % lang)
        for g, items in group:
            o.append('<h3>%s</h3><table>%s</table>' % (html.escape(g), ''.join('<tr><td><b>%s</b></td><td>%s</td></tr>' % (html.escape(l), html.escape(h)) for l, h in items)))
        o.append('</div>')
    o.append('</div>')
    return '\n'.join(o).replace('<div class="leg-en">\n','<div class="leg-en">').replace('<div class="leg-de">\n','<div class="leg-de">')
def screens_md():
    o = []
    for t, items in SCREENS:
        o.append('#### %s\n' % t); o += ['- %s' % x for x in items]; o.append('')
    return '\n'.join(o)
def menu_md(rows):
    o = ['Generated from the firmware (labels and help lines as on the radio).', '']
    for g, items in rows:
        o += ['#### %s' % g.title().replace('&', '&'), '', '| Entry | What it does |', '|---|---|']
        o += ['| %s | %s |' % (l.replace('|', '/'), h.replace('|', '/')) for l, h in items]; o.append('')
    return '\n'.join(o)
rows = menu_rows()
open(os.path.join(root, 'web', 'manual_screens.html'), 'w').write(screens_html())
open(os.path.join(root, 'web', 'manual_menu.html'), 'w').write(menu_html(rows, menu_rows(True)))
rp = os.path.join(root, 'README.md'); r = open(rp).read()
for tag, body in (('SCREENS', screens_md()), ('MENU', menu_md(rows))):
    a, b = '<!-- %s:BEGIN (generated by tools/mkmanual.py) -->' % tag, '<!-- %s:END -->' % tag
    if a in r: r = r[:r.index(a) + len(a)] + '\n' + body + '\n' + r[r.index(b):]
open(rp, 'w').write(r)
print('mkmanual: %d screen sections, %d menu entries' % (len(SCREENS), sum(len(i) for _, i in rows)))
