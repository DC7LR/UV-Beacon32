# UV-Beacon32

**A dedicated APRS-only tracker firmware for the Baofeng UV-32, plus a web flasher and GPX companion.**
Version 0.48.0 · GPL-3.0-or-later · © 2026 Alexander Hafner, DC7LR

> ### Built on WaveX ❤️
> UV-Beacon32 exists because of **[WaveX](https://wavexradio.com)** (GPL-3.0), the open firmware for the UV-32.
> Every low-level driver in this firmware is WaveX's code, **taken unchanged** into [firmware/wx_hw.h](firmware/wx_hw.h)
> (with the WaveX source line numbers of each piece): start-up, cable serial and the update-loader watch, pins,
> ST7789 screen bus, fonts, keypad and talk button, the radio-chip (BK4819-family) 3-wire bus, battery ADC, GPS UART
> and NMEA parser, and the external SPI NOR flash driver with its deep power-down. The radio-chip set-up, transmit
> sequence, factory power table, crystal trim and the Bell 202 tone method follow WaveX's rf_start / rf_tune / tx_start /
> tx_stop / ap_send. The loader protocol and block scrambling used by the web flasher, and the cable frame format, are
> WaveX's as well. Thank you to the WaveX authors.
>
> APRS symbol artwork: the aprs.fi high-resolution symbol set by Heikki Hannikainen OH7LZB (vectorised from the classic set by G4IDE / KH4G / WA8LMF; most symbols CC BY-SA 2.0; bicycle from Wikimedia Commons), see [assets/aprs-symbols/](assets/aprs-symbols/).

**Transmitting requires an amateur radio licence.** The firmware ships with callsign N0CALL and refuses to transmit until you enter your own.

## Contents
- [What's new](#whats-new)
- [Features](#features)
- [Quick start](#quick-start)
- [User manual](#user-manual): [keys](#keys), [screens](#screens), [menu reference](#menu-reference)
- [Flashing](#flashing) · [GPX download](#gpx-download) · [Build](#build) · [Tests](#tests)
- [External flash map](#external-spi-nor-flash-map-2-mb-chip) · [Roadmap](#roadmap-v2) · [License](#license)

## What's new

**New in 0.48.0** (everything new since the public release 0.45)
- **Version numbers with three parts** from now on: 0.48.0. The cable/BLE version reply still carries major.minor only (0.48), so older pages keep working.
- **Corner beacons work in the car (0.46):** distance and standstill beacons still wait for the min interval (30/60 s), but a corner (Corner angle, above Corner min speed) may beacon already **8 s** after the last beacon. **Corner angle Off** (radio menu or the page: Off / 20 / 30 / 45 / 60°) switches corner beacons off completely.
- **Calibrated TX power (0.46, 0.47, 0.48.0):** BK4819 register 0x36 = (PA bias << 8) | gain byte, Low / Mid / High = the factory-calibrated bias rows for the frequency. 0.1W = (Low × 9/16) << 8 | 0xD7, 0.4W = (Low × 13/20) << 8 | 0xD7 (0.47: 5/8, measured 0.32 W), 1.6W = (Low × 4/5) << 8 | 0xD7, 6.4W = ((Low + Mid) / 2) << 8 | 0xD7, Max = High << 8 | 0xFF. Measured with v0.47 on the RD106P into a dummy load: 0.13 W / 0.32 W / 1.72 W / 6.09 W / 10.3 W.
- **Back to Car: clear the Car spot (0.46) with on-screen hint (0.47):** with goal Car and a saved spot, press Down twice (the first press asks, any other key cancels). While a spot is saved the key line reads **P2:park 0:goal DOWNx2:Clr**.
- Smaller firmware (0.46): no signed 64-bit divide linked, identical code folded.

**New in 0.47**
- **TX power 0.1 W, 0.4 W and 1.6 W retuned** after the v0.46 hardware measurement (SW-33 Plus / RD106P into a dummy load: Low × 5/8 with gain byte 0xD7 gave 0.35 W on the RD106P; 6.4W 6.4–6.8 W; Max 10.9–11.5 W; the old 0.1W and 0.4W were below the meters' threshold). BK4819 register 0x36 = (PA bias << 8) | gain byte, Low / Mid / High = the factory-calibrated bias rows for the frequency: 0.1W = (Low × 9/16) << 8 | 0xD7, 0.4W = (Low × 5/8) << 8 | 0xD7, 1.6W = (Low × 4/5) << 8 | 0xD7. 6.4W = ((Low + Mid) / 2) << 8 | 0xD7 and Max = High << 8 | 0xFF stay as in 0.46. Please re-measure.
- **Back to Car: clear hint on screen.** With goal Car and a saved parking spot the key line reads **P2:park 0:goal DOWNx2:Clr**; without a saved spot, or with goal Zone 1 / Target, it stays P2:park 0:Car/Zone/Target. Clearing itself is unchanged (Down twice, first press asks).

**New in 0.46**
- **Corner beacons work in the car.** Before, the min interval (30/60 s) also blocked corners, so at car speed the distance beacon always came first and turns were cut off. Now distance and standstill beacons still wait for the min interval, but a corner (Corner angle, above Corner min speed) may beacon already **8 s** after the last beacon. Privacy zones still stay silent. **Corner angle Off** (radio menu or the page's Setup tab: Off / 20 / 30 / 45 / 60°) switches corner beacons off completely.
- **TX power 1.6W and 6.4W lowered** (measured on a UV-32 into a dummy load with v0.45: 1.6W gave 4.8 W, 6.4W gave 8.4 W, Max 10.7 W). BK4819 register 0x36 = (PA bias << 8) | gain byte, with the factory-calibrated bias rows (Low / Mid / High) for the frequency: 1.6W = (Low × 5/8) << 8 | 0xD7, 6.4W = ((Low + Mid) / 2) << 8 | 0xD7. 0.1W (Low/4, 0x57), 0.4W (Low/2, 0x97) and Max (High, 0xFF) are unchanged. The new levels are estimates: please re-measure.
- **Back to Car: clear the Car spot.** With the goal Car and a saved spot, press Down twice: the first press asks (DOWN again: clear Car), any other key cancels, the second deletes the spot (saved at once) and shows Car spot cleared. Key guide and manual updated.
- Smaller firmware: no signed 64-bit divide linked any more and identical code folded (lld --icf=safe), so the map budget stays 45,056 bytes.

**New in 0.45**
- **Fix: FM comes back after a beacon.** Before, the screen still said ON but stayed silent until 0 off / 0 on. Now, after every beacon the radio chip is put to sleep first and the FM chip is set up again from scratch (audio switch, init, stored frequency, speaker).
- **Fix: Bluetooth GPX download** ("read failed at 0x180000"). Replies of 256 bytes overflowed the Bluetooth serial module; the page now reads the track over Bluetooth in 64-byte pieces and retries a failing piece with 32 and 16 bytes, with a clear message if even that fails. The cable download is unchanged (256 bytes).
- **Privacy zones:** the menu shows the full 10-character locator; the locator editor opens with it filled in. Saving an empty locator (or lat,lon) clears the zone position. On the page each zone has a **Clear position** button and its locator box is filled from the radio; 4, 6, 8 and 10 characters are accepted everywhere.
- **Height and distance filter:** Up/Down use a smoothed GPS height (about 16 s) and count only changes of 10 m or more (was 5 m on the raw height; GPS height noise added well over 100 m on a flat drive). Distance is no longer added below 1.5 km/h, and short steps need 3 km/h, so standing still adds nothing.
- Status bar: a gap between the FM tag and the voltage. FM screen: the help lines no longer repeat the footer (OK / #).
- Flasher page: tabs (Overview, Flash, Setup, Data & GPX, Manual), full screen width, numbered steps 1-8 in a logical order, a "New in 0.45" box and evenly laid out feature cards. The manual explains every screen, every key and every menu entry (the menu reference is generated from the firmware).

**New in 0.44**
- **FM radio** (new fifth main screen, after the Map): the radio's FM broadcast chip (RDA5807 type on the PF4/PF5 two-wire bus, address 0x60 with 0x22 as fallback, audio switch PA13 — the same driver as WaveX 9.0). 87.5–108.0 MHz in 0.1 MHz steps, signal bar, seek, direct frequency entry and 4 presets. The last frequency and the presets are kept in the extras record (survive power-off). Volume is the radio's volume knob.
  - FM keeps playing on the other screens until you press 0 on the FM screen; a small green **FM** in the status bar shows it is on.
  - Before every beacon (busy-channel check and transmit) FM is muted and the speaker is switched back to the radio chip; afterwards FM continues. FM is turned off before a Bluetooth firmware update and when the battery drops below the Low batt limit.
  - The band is always 87.5–108.0 MHz: the APRS frequency setting (EU / ITU2 / ITU3) is not a broadcast region.
- **Top knob** (the clicking encoder, PC8/PC9 with pull-ups): turning it switches screens like # (clockwise = next: Tracker → Speedo → Parking → Map → FM radio, counter-clockwise = back); in the menu, subpages, history and key guide it moves like Up/Down. Ignored while the keys are locked; when the screen is dark, the first click only wakes it. Menu → DISPLAY & THEME → **Knob: Screens / Off** (default Screens).
- Key guide: new page "KEYS: FM RADIO" (7 pages now); the Global page lists the knob.
- Smaller firmware with nothing removed: section garbage collection, no inlining, link-time optimisation (the RAM-resident BLE updater is checked at build time to stay self-contained), and the help texts are packed (tools/mkhelp.py, byte-pair code; unpacked on the radio). The debug lines on the cable port are gone. The offline map keeps its 45,056 bytes.
- Fix: the Track log help gave a wrong point count; it now says 30,600 (the GPX ring size since 0.42).

<details><summary>Older versions (0.3 - 0.43)</summary>

**New in 0.43**
- Fix: pressing OK on a menu item that opens the text/number editor (Profile name, Callsign, Comment, Custom kHz, zone names, zone grids, zone lat,lon, Target locator) now shows the EDIT screen immediately. Before, it appeared only after the next key, and that key was acted on (UP/DOWN deleted a character).
- The EDIT screen of locator fields (Target, zone grids) shows "4-10 chars, e.g. JO21AB" instead of "*: space (names, comment)"; the delete hint reads "UP/DOWN: delete" (UP and DOWN both delete), matching the key guide.
- Menu rows: values are shown up to 12 characters (was 8). The Target row is labelled "Target" so a 10-character locator fits; "Frequency" -> "Freq", "Packet format" -> "Packet", "Profile name" -> "Prof name", "Bluetooth BLE" -> "Bluetooth", zone " radius" -> " rad."; long custom zone names (> 6 chars) appear as Z3/Z4 in their sub-rows; Comment and zone-name previews are limited so their labels stay complete.
- Key guide page 6: the symbol line reads "*=.  P1=-  P2=,".

**New in 0.42**
- Key guide (Menu → TOOLS & DATA → Key guide, above About): one page per screen (Global, Tracker, Speedo, Parking/Back-to-Car, Map, Menu), every binding taken from the key handlers.
- Target navigation: a 4/6/8/10-character Maidenhead locator (Menu → TOOLS & DATA → Target locator or Bluetooth remote control, id 35); the Parking screen's key 0 now cycles Car → Zone 1 → Target with arrow and distance. Stored in a new extras journal ("BXTR", 0x1F8000).
- Packet format option (BEACONING & RADIO): Uncompressed (default), Compressed (APRS 1.01 ch. 9) or Mic-E (ch. 10, "En Route"). Comment, /A= altitude (compressed) or Mic-E altitude, course/speed per spec. Tested against the spec vectors (5L!! / <*e7 / /5L!!<*e7>7P), an in-test decoder and the aprslib parser.
- GPX route on the offline map: upload a .gpx (track or route, up to 3,070 points) over Bluetooth into 0x1FA000–0x1FFFFF; drawn as a blue line with a black outline on the Map view. Clear on the radio (Clear GPX route) or on the page.
- Altitude profile on the Speedo: last 88 samples (every 20 s with a GPS fix, ~29 min) next to the altitude.
- Privacy zones: 4–10 character locators on the radio and on the page (one locator box per zone).
- Web page: Controls card by screen (incl. Map), Offline Map card, comment field with live 35-character counter, user manual with screenshots rendered from the firmware's drawing code.
- GPX ring now 120 sectors (30,600 points) to make room for the extras journal and the route; Bluetooth C read covers settings + extras (372 bytes).

**New in 0.41**

- **Bluetooth "Read from radio" fixed**: the settings reply was one unbroken 343-byte burst into the BLE serial module (no flow control, ~20-byte notifications) and got lost; replies now go out in paced 20-byte groups and the page reads the settings in CRC-checked 64-byte chunks (C offset,length) with retries. Notifications are copied with their offset/length, writes are paced, replies are found by their ACK/NAK byte.
- **Restart radio** over Bluetooth shows a friendly "restarting" message (no raw GATT error) and reminds you to switch Bluetooth back on (Settings -> TOOLS & DATA -> Bluetooth BLE).
- **Time & location sync** (BLE command T: UTC u32 + flags + lat/lon in 1e-6 degree): the page sends the computer's clock and, if allowed, its location (browser geolocation or a typed Maidenhead / lat,lon). Fallback only: live GPS time and a GPS fix always win; the GPS icon and satellite count are never faked. Clock, date, Auto-Sun, sunrise/sunset, locator and map centring work indoors.
- **Remote control with every setting** in the radio's 6 menu groups (4 profiles, 4 zones nested); only changed values are written.
- **Map previews** drawn from the real packs; APRS symbols moved to the bottom of the page.
- **German weekdays** (So, Mo, Di, Mi, Do, Fr, Sa); **Back to Car** uses the same status bar as Home, Speedo and Map; **sunrise/sunset** on the Speedo.

**New in 0.4**
- **Map labels**: town names never overlap (bounding-box collision check), are drawn transparent (no box hiding roads/forest), use a compact 5x7 font at the overview zooms Z1-Z3, and key **5** hides/shows them (footer "5:Lbl").
- **Roads**: motorways and federal roads are drawn 2 px wide; minor roads brighter in the Dark theme.
- **Scale bar**: the cryptic "T1" is replaced by a real distance bar (500 m, 2 km, 1 mi, 500 ft ...), computed from the zoom level and the map's latitude-corrected grid, metric or imperial.
- **Settings** use the larger 11x23 font (8 rows, 19 columns) at both levels and on the value subpages.
- **Home** heading shows the 16-point compass name next to the degrees (123° SE).
- **Bluetooth (BLE)**: Menu > TOOLS & DATA > Bluetooth BLE. Powers the UV-32's BLE serial module (PC5), moves USART1 to its pins (PB6/PB7), hunts its speed like WaveX, pauses the GPS while on and restores it when off; the status-bar icon is accent-coloured when on and blue when a PC is linked. Over the link (service FFE0 / characteristic FFE1) the web page speaks the cable link's 5A A5 frames: V version, R GPX read (only >= 0x170000), C read settings, W set one validated field (callsign, SSID, profile, symbol, frequency/custom kHz, path, power, auto beacon, units, theme, comment, privacy zones + names), S save, X beacon now / restart / key press, U firmware update.
- **Firmware update over Bluetooth** is WaveX 9.0's own BLE update: after U<len,crc32> the radio copies a small routine to RAM and, with interrupts off, requests page after page (N + 3 hex digits), takes A5 5A + page + 1024 bytes + CRC32, erases/writes/verifies each 1 KB page, writes the first page (the start address the loader checks) last and restarts after the whole-image CRC32 matches. The loader (< 0x08001000) and anything from 0x0801F000 are refused by the routine; an interrupted update leaves the loader waiting for the normal cable flash. Battery >= 7.2 V, image 4-120 KB (firmware + selected map, same image as the cable flash). Untested on hardware so far.

**New in 0.3**
- **Modular Offline Map**: Germany Overview (borders of all 16 states, motorways, major cities, <= 10 KB) or 1-4 Bundeslaender with state border, forests, motorways, federal roads (Tier 1 also minor roads where they fit) and towns. The free flash behind the firmware (122,880 B minus the firmware rounded up to 2 KB) is shared: 1 state = Tier 1 (finest) ... 4 states = Tier 4. The web flasher has a map card with live preview (firmware size, map size, tier, remaining flash and bar), a hard cap of 4 states, an overflow guard that disables flashing, and splices the UBM3 packs (magic, version, CRC-16, bbox, delta-coded int8/int16 polylines, labelled places) onto the image (or downloads a .bin). On the radio, # cycles Tracker -> Speedo -> Parking -> **Map**: zoom with UP/DOWN, switch loaded states with P1/P2, pan with 2/4/6/8, 0 = back to GPS; GPS marker with breadcrumb, all drawing inside the 10 px margin. Without packs: "No map loaded - select in web flasher". Packs are generated by tools/mkmaps.py from BKG open data: **(c) GeoBasis-DE / BKG (2026) dl-de/by-2-0** (VG2500, DLM1000).
- **Satellites** in the shared status bar (Home, Speedo, Map) and on Home next to the GPS status ("--" while the GPS is off).
- **One status bar on Home, Speedo and Map** (same 22 px bar inside the 10 px margin): callsign-SSID (Map: map name), Bluetooth icon, GPS icon + satellites, heading with mini compass, battery. It refreshes live on the Map too; the map window starts below it. Speedo shows only the cardinal direction + mini compass at the bottom (GPS/sats/degrees are in the bar).
- **Fixed blue triangle** at 12 o'clock on the Home compass rose (direction of travel; red-safe in Night Red).
- **Settings by category**: the top level lists only the 6 categories with a two-line help each; OK opens a category, BACK returns to the list, BACK again to Home.
- **4 Privacy Zones**: Home and Work (fixed names) plus Zone 3 and Zone 4 (renameable, empty -> default name); each with GPS / Maidenhead (e.g. JO21AB) / lat,lon centre and radius (Off, 250 m, 500 m, 1 km, 2 km); all four suppress automatic beacons (QUIET ZONE).
- **Auto beacon master switch** at the top of Beaconing & Radio (default On). Off = no automatic beacons, status BEACON OFF; the PTT manual beacon still works.
- Config version 3 (340 bytes): v1 and v2 records are migrated (callsign, units, standstill, Home/Work kept; zones 3/4 Off; auto beacon On).

</details>

## Features

- **Autostart**: boots straight into tracker mode, powers the GPS, starts Smart Beaconing at the first fix.
- **Bezel-safe layout (0.2)**: every screen keeps a 10 px margin on all four sides (the UV-32's deep bezel covers 8–10 px), enforced by clipped drawing helpers.
- **Three screens**, toggled with one key (#): Tracker (0.2 redesign: status bar with callsign-SSID, Bluetooth icon (dim until BLE in v2), GPS icon + satellites, heading in degrees with a mini compass, battery; card with state, time, date and your official APRS symbol; a live compass rose driven by GPS course over ground (the UV-32 has no magnetometer; Heading-up or North-up, dashed when standing still / no fix); the current 6-character Maidenhead locator updated with every fix; speed, coordinates, altitude, frequency, beacons, trip), Speedo (same status bar as Home, huge double-size speed, trip, altitude, time, direction), Parking (one key saves the car position; live distance and arrow back to the car or the Home zone).
- **Menu (0.2)**: grouped under section headings (Identity & Symbol, Beaconing & Radio, Privacy Zones, Display & Theme, Power & Logging, Tools & Data) with colour accents; OK on a list option opens a subpage with all values (current one marked), P1/P2 still change values inline; a two-line help box under every option explains what it changes (e.g. Send CSE/SPD: course and speed in beacons, 090/045); About page.
- **Themes**: Dark, Night Red, Day, Auto Sun (solar elevation from GPS time + position, switches at sunrise/sunset with hysteresis). * cycles them on the main screens.
- **Smart Beaconing**: movement radius 50/100/200/300/500/1000 m, minimum interval 30/60 s, standstill beacon Off/15/30/60 min or 2/4/6/8/10/12/18/24 h, corner pegging (Off/20/30/45/60°) only above a minimum speed (5–50 km/h, default 15); since 0.46 a corner may beacon 8 s after the last beacon instead of waiting for the minimum interval.
- **Privacy Zones**: two zones with free-text names (default Home / Work, 12 characters), centre from current GPS, 6-character Maidenhead (e.g. JO21AB) or lat,lon; radius Off/250 m/500 m/1 km/2 km. Automatic beacons are suppressed inside and resume on exit (status QUIET ZONE).
- **APRS**: AX.25 UI frame, destination APZB32, paths WIDE1-1,WIDE2-1 / WIDE1-1 / WIDE2-1 / direct, uncompressed position, optional CSE/SPD and /A= altitude, editable comment, optional battery voltage (e.g. 7.9V), CRC-16/X.25 FCS, HDLC bit stuffing, NRZI, configurable TX delay (150/300/500 ms of flags) and 3 tail flags. Symbols drawn with the **official APRS pictograms** (aprs.fi symbol set by OH7LZB, [github.com/hessu/aprs-symbols](https://github.com/hessu/aprs-symbols), the sample icons cited by [how.aprs.works/aprs-symbols](https://how.aprs.works/aprs-symbols/)): Car />, Van /v, Truck (18-wheeler) /u, Pickup /k, Motorcycle /<, Bicycle /b, Jogger /[, RV/Camper /R, Boat /s, Balloon /O, House /-, Portable/Campground /; (v1 settings with HT /$ migrate to Portable). tools/mkicons.py converts the official 128 px renders (assets/aprs-symbols/) into 16x16 sprites with up to 3 of the official colours (firmware/ub_icons.h, 912 bytes): 32x32 on the Tracker card, 16x16 as your position on the Map and next to each choice in Menu → APRS symbol. Dark theme lifts black outlines so they stay visible, Day uses the official colours, Night Red turns every colour into a red of the same brightness. The web flasher shows the same 12 official icons.
- **Units**: Metric (m, km, km/h) or Imperial (ft, yd, mi, mph) for every on-screen distance, altitude and speed (Settings > Display & Theme > Units, OK opens the subpage). The radio packet is unaffected: APRS altitude `/A=` is always feet and CSE/SPD knots.
- **Frequencies**: EU 144.800, EU 70 cm 432.500, ITU2 144.390, ITU3 144.640 / 144.660, Custom (144–148 / 420–450 MHz only).
- **TX power** steps 0.1 W / 0.4 W / 1.6 W / 6.4 W / Max, all from the radio's own factory-calibrated bias rows (as WaveX does): Max = High row; 6.4 W = halfway between the Low and Mid bias; 1.6 W = 4/5, 0.4 W = 13/20 and 0.1 W = 9/16 of the Low bias (v0.47; all four with the Low row's gain byte 0xD7). The watt labels are nominal targets – please verify with a power meter / spectrum analyzer and attenuator into a dummy load.
- **Busy Channel Lockout (CSMA)** before every packet (default On), up to 5 tries with random back-off.
- **4 Quick Profiles** Car / Bike / Hike / POTA, each with its own name, symbol, SSID, radius, power and comment (P1 cycles).
- **Low-battery protection**: below the threshold (6.0–7.4 V, default 6.8 V) automatic beacons stop; manual PTT beacons still work.
- **Statistics / Trip log / GPX**: lifetime ODO and beacons, current trip as a day counter that 0/OK resets on the statistics screen while Total ODO and Total Beacons stay (drift-filtered distance, max/avg speed, min/max altitude, gain/loss with 5 m hysteresis, beacons, moving/active time, grid), Save & Reset Trip into a 768-entry history, GPX ring buffer of 30,600 points, download as .gpx from the web page.
- **Power saving**: the radio chip sleeps (factory nap) except during CSMA + TX; display timeout 15 s–2 min/never and brightness; GPS power duty-cycling on PB0 when inside a privacy zone or stationary with Eco GPS on.
- **Factory reset** with confirmation.

## Quick start

1. Open the flasher page (index.html) on a computer (Mac or PC) with Chrome or Edge.
2. Tab **Flash**: pick an offline map (optional), then flash over the K1/CH340 cable (or over Bluetooth once UV-Beacon32 runs).
3. On the radio: Menu -> IDENTITY & SYMBOL -> Callsign. Until it is set the tracker does not transmit.
4. Tab **Setup**: Menu -> TOOLS & DATA -> Bluetooth = On, connect, **Read from radio**, change settings, **Save to radio**.
5. Tab **Data & GPX**: download the track log as .gpx (cable or Bluetooth) or upload a GPX route for the map.

## User manual

### Keys

| Key | Main screens | Menu |
|---|---|---|
| # | next screen (Tracker → Speedo → Parking → Map → FM radio) | Key guide: next page |
| Top knob | turn: next / previous screen (clockwise = next); ignored when locked; first click wakes a dark screen | Up / Down (menu, subpage, history, key guide) |
| * | quick theme; hold: key lock | (comment editor: space) |
| PTT short | manual beacon | – |
| OK | open settings | edit / run item |
| Up / Down | Parking (goal Car): Down twice clears the Car spot; Map: zoom | select item (in editors: delete) |
| P1 / P2 | P1 next profile; P2 Set Parking (Parking screen) or Statistics | change value inline |
| OK (on a list option) | – | open the value subpage; OK selects, Back cancels |
| 0 | Parking: goal Car / Zone 1 / Target; Map: back to GPS; Statistics: reset current trip (press twice) | – |
| Map | Up/Down zoom, P1/P2 previous/next map, 2/4/6/8 pan, 0 GPS, 5 labels | – |
| Back | screen off | save and leave |

**FM radio screen**

| Key | FM screen |
|---|---|
| 0 | FM on / off (FM keeps playing on the other screens until turned off) |
| Up / Down | tune ±0.1 MHz (hold to repeat; wraps 108.0 ↔ 87.5) |
| P1 / P2 | seek down / up (any key stops the seek) |
| 8, 9 or 1 first | type the frequency: 3 digits from 8/9 (945 = 94.5 MHz), 4 digits from 1 (1035 = 103.5 MHz); Back cancels |
| * then 1–4 | recall preset 1–4 |
| * * then 1–4 | store the current frequency in preset 1–4 |
| # / knob | next screen; OK menu; Back screen off (FM keeps playing) |

Text editors use multi-tap (2 = ABC2 …, 1 = -/.1, 0 = space/0). Number editors: digits, * = '.', P1 = '-', P2 = ','.

### Screens

<!-- SCREENS:BEGIN (generated by tools/mkmanual.py) -->
#### Status bar (top of Tracker, Speedo, Back to Car, Map, FM)

- Left: your callsign-SSID (NO CALL in orange until you set one), or the screen's name.
- Bluetooth icon: grey = off, accent colour = on and waiting, blue = linked to the page.
- GPS icon and satellite count: green = position fix, orange = searching, grey = GPS paused (eco mode, quiet zone or Bluetooth on).
- Small compass and heading in degrees (grey while standing still).
- Green FM when the FM radio is playing; battery voltage on the right (red below the Low batt limit).

#### Screen 1 - Tracker

- Status line (what the tracker is doing, e.g. LOW BATT) and the satellites in use.
- LOCATOR: your 6-character Maidenhead locator. Without a fix it shows LAST LOCATOR (last GPS position) or LOCATOR (BT) (position sent by the page).
- HEADING: course in degrees with the 16-point direction (N, NNE ...), speed, and the compass rose that turns with your course.
- Your APRS symbol, the position, altitude and the APRS frequency in use.
- Beacons sent and how many minutes ago the last one went out; trip distance. P2 opens the statistics.

#### Screen 2 - Speedo

- Big speed in km/h or mph (Menu - Units).
- TRIP distance, ALT with a bar profile of the last ~29 minutes (one bar every 20 s), TIME, sunrise and sunset for your position, DIR (direction of travel).

#### Screen 3 - Back to Car / Home / Target (Parking)

- Key 0 switches the goal: Car -> Zone 1 (Home) -> Target. The status bar says TO CAR, TO HOME or TO TARGET.
- Car: P2 saves your current position as the parking spot (needs a GPS fix). Without a saved spot the screen says No parking saved - P2: Set Parking here.
- Car: Down twice clears the saved parking spot (the first press shows DOWN again: clear Car, any other key cancels; then Car spot cleared). While a spot is saved and the goal is Car, the key line shows P2:park 0:goal DOWNx2:Clr.
- Home: the centre of privacy zone 1 (set it in Menu - PRIVACY ZONES). Not set: Zone 1 not set.
- Target: any 4-10 character locator from Menu - TOOLS & DATA - Target (or the page). It shows TARGET and the locator; not set: No target set.
- The arrow points to the goal and the distance is shown below it. While you move, the arrow is relative to your direction of travel (arrow = ahead); standing still it is north-up (N up).
- The goal's locator is shown in the middle; Bearing gives the direction in degrees. Waiting for GPS fix until the GPS has a position.

#### Screen 4 - Offline Map

- Your position with a breadcrumb trail and a scale bar on the map you flashed (Germany overview or 1-4 Bundeslaender).
- UP/DOWN zoom, P1/P2 previous/next map, 2/8 pan north/south, 4/6 pan west/east, 0 back to your GPS position (follow), 5 town labels on/off.
- An uploaded GPX route is drawn as a blue line with a black outline. Without a map, P1/P2 work as on the Tracker.

#### Screen 5 - FM radio

- Big frequency in MHz, signal bar, ON/OFF state, the four presets (the current one highlighted).
- 0 on/off; UP/DOWN 0.1 MHz (hold to repeat; 108.0 wraps to 87.5); P1/P2 seek down/up (any key stops a seek).
- Type a frequency: 945 = 94.5 MHz, 1035 = 103.5 MHz (start with 8, 9 or 1; BACK cancels).
- * then 1-4 recalls a preset; * * then 1-4 stores the current frequency. Frequency and presets survive power-off.
- FM keeps playing on the other screens until you press 0 here. It is muted while a beacon goes out and comes back by itself; it switches off for a Bluetooth update and at low battery. Volume = the volume knob.

#### Statistics (P2 on the main screens)

- TOTAL: odometer and all beacons ever sent - never reset.
- CURRENT TRIP (day counter): distance, max and average speed, altitude range, Up/Down (height gained and lost: smoothed GPS height, counted in steps of 10 m), beacons, moving and active time, locator, stored track points.
- 0 or OK twice resets the current trip; odometer and totals stay. Menu - Save+reset trip stores it in the trip history first.

#### Menu, editors and key guide

- OK opens the menu: six groups; UP/DOWN choose (hold to repeat), OK opens, P1/P2 change a value directly, BACK goes up and saves on leaving.
- Lists open a value page: UP/DOWN choose, OK sets, BACK keeps the old value.
- Text editors use multi-tap (2 = ABC2 ...; 1 = - . 1; 0 = space/0), UP/DOWN delete, OK saves, BACK cancels. Number editors: digits, * = '.', P1 = '-', P2 = ','.
- Zone locator editors open with the current 10-character locator; delete it and press OK on the empty field to clear the zone position.
- Key guide (TOOLS & DATA): one page per screen with every key; UP/DOWN or P1/P2 or # page through it.

<!-- SCREENS:END -->

### SSID and APRS symbol

The **SSID** is the number after your callsign (e.g. DC7LR-7). It tells other stations what kind of station you are, following the APRS SSID recommendations (aprs.org). For the UV-32, 7 suits a handheld / portable and 9 a car. The web page (Setup, step 4) shows the meaning next to every SSID.

| SSID | Meaning |
|---|---|
| 0 | primary / fixed station |
| 1 | generic additional (digi, mobile, WX) |
| 2 | generic additional (digi, mobile, WX) |
| 3 | generic additional (digi, mobile, WX) |
| 4 | generic additional (digi, mobile, WX) |
| 5 | other networks (D-STAR, smartphones / apps) |
| 6 | special activity, satellites, camping, 6 m |
| 7 | handheld / portable |
| 8 | boats, RVs, second mobile |
| 9 | primary mobile |
| 10 | internet, iGates, Winlink, EchoLink |
| 11 | balloons, aircraft, spacecraft |
| 12 | one-way trackers, APRStt, telemetry |
| 13 | weather stations |
| 14 | truckers |
| 15 | generic additional |

**APRS symbol:** the radio offers 12 symbols, all from the primary table (/): Car, Van, Truck, Pickup, Motorcycle, Bicycle, Jogger, RV/Camper, Boat, Balloon, House, Portable. The web page shows each as a pictogram with its name. The alternate table (\) is not offered.

Symbol artwork: the aprs.fi symbol set by Heikki Hannikainen OH7LZB ([github.com/hessu/aprs-symbols](https://github.com/hessu/aprs-symbols)); most symbols CC BY-SA 2.0, see assets/aprs-symbols/.

### Menu reference

<!-- MENU:BEGIN (generated by tools/mkmanual.py) -->
Generated from the firmware (labels and help lines as on the radio).

#### Identity & Symbol

| Entry | What it does |
|---|---|
| Profile | Active quick profile: name, symbol, SSID, radius, power |
| Prof name | Rename this profile (shown on screen), up to 7 chars. |
| Callsign | Your licensed callsign. TX stays off until it is set. |
| SSID | SSID suffix: -9 car, -7 HT, -12 bike (per profile). |
| APRS symbol | APRS map symbol for this profile: Car />, Jogger /[ |
| Comment | Free text sent after the position in every beacon. |
| Append batt | Append battery voltage (e.g. 7.9V) to the comment. |

#### Beaconing & Radio

| Entry | What it does |
|---|---|
| Auto beacon | Master switch for automatic beacons (PTT still works). |
| Freq | APRS channel used for TX: EU 144.800 or regional. |
| Custom kHz | Own frequency in kHz when Frequency = Custom. |
| TX power | Transmit power step. Lower saves battery, Max = reach. |
| Path | Digipeater path: how far your beacon is relayed. |
| Send CSE/SPD | Send GPS course and speed in beacons, e.g. 090/045. |
| Send altitude | Send the altitude in the beacon (feet in the packet, as APRS requires). |
| Move radius | Beacon after moving this far (Smart Beaconing). |
| Min interval | Shortest time between two automatic beacons. |
| Standstill | Beacon when standing still every 15 min to 24 h or Off |
| Corner angle | Turn beacon (8 s after the last one). Off = no turns. |
| Corner min | Turn beacons only above this speed (no GPS jitter). |
| Busy lockout | Listen before TX and wait while the channel is busy. |
| TX delay | Flag preamble before data so receivers can lock on. |
| Packet | APRS position format: plain, compressed or Mic-E |

#### Privacy Zones

| Entry | What it does |
|---|---|
| Zone 1 radius | Quiet radius: no automatic beacons inside this circle. |
| Zone 1: set from GPS | Set the zone centre to your current GPS position. |
| Zone 1 locator | Centre from a 4-10 char locator. Empty+OK: clear. |
| Zone 1 lat,lon | Centre as lat,lon, e.g. 51.05,4.04. Empty+OK: clear |
| Zone 2 radius | Quiet radius: no automatic beacons inside this circle. |
| Zone 2: set from GPS | Set the zone centre to your current GPS position. |
| Zone 2 locator | Centre from a 4-10 char locator. Empty+OK: clear. |
| Zone 2 lat,lon | Centre as lat,lon, e.g. 51.05,4.04. Empty+OK: clear |
| Zone 3 name | Free-text name of zone 3, empty = Zone 3 (12 chars). |
| Zone 3 radius | Quiet radius: no automatic beacons inside this circle. |
| Zone 3: set from GPS | Set the zone centre to your current GPS position. |
| Zone 3 locator | Centre from a 4-10 char locator. Empty+OK: clear. |
| Zone 3 lat,lon | Centre as lat,lon, e.g. 51.05,4.04. Empty+OK: clear |
| Zone 4 name | Free-text name of zone 4, empty = Zone 4 (12 chars). |
| Zone 4 radius | Quiet radius: no automatic beacons inside this circle. |
| Zone 4: set from GPS | Set the zone centre to your current GPS position. |
| Zone 4 locator | Centre from a 4-10 char locator. Empty+OK: clear. |
| Zone 4 lat,lon | Centre as lat,lon, e.g. 51.05,4.04. Empty+OK: clear |

#### Display & Theme

| Entry | What it does |
|---|---|
| Theme | Colours. Auto Sun: Day by day, Night Red after dusk. |
| Compass | Compass rose: Heading up turns the card; North up. |
| Display off | Backlight turns off after this idle time (or never). |
| Brightness | Backlight brightness. Lower values save battery. |
| Time zone | Local time offset from UTC for clock, date and stats. |
| Clock | Clock format: 24 hours or 12 hours with am/pm. |
| Units | Switch screen units between Metric and Imperial. |
| Knob | Top knob: Screens = turn to change screen; lists UP/DN. |

#### Power & Logging

| Entry | What it does |
|---|---|
| Low batt | Below this voltage auto beacons stop (PTT works). |
| Eco GPS | Power the GPS down while standing still > 5 min. |
| Track log | Record your track in the GPX log (30,600 points). |

#### Tools & Data

| Entry | What it does |
|---|---|
| Statistics | Odometer and current trip; 0 there resets the trip. |
| Trip history | Browse saved trips: date, distance, speed, altitude. |
| Save+reset trip | Store the current trip in history, then start anew. |
| Erase track | Delete all recorded GPX track points (asks first). |
| Cable link GPX | Read-only cable link: get your GPX on the web page. |
| Bluetooth | BLE link to the web page: config, GPX, flash. GPS off |
| Target | Destination as Maidenhead 4-10 chars; 0 on Parking. |
| Clear GPX route | Remove the GPX route that the web page put on the map |
| Factory reset | Restore all defaults and clear stats (asks first). |
| Key guide | What every key does, one page per screen. UP/DN |
| About v | Version, credits, licence and flash safety info. |

<!-- MENU:END -->

## Flashing

Open index.html (or the GitHub Pages site) in Chrome/Edge, connect the K1/CH340 programming cable, press **Connect & flash**, then switch the radio off and on. The radio's update loader (never overwritten) takes the 1 KB blocks. You can flash WaveX the same way at any time. **There is no known way back to the original Baofeng firmware** (see the [WaveX notes](https://wavexradio.com/safety)).

## GPX download

Radio on a main screen, cable in, press **Connect & download .gpx**. The page sends a run of 0xFF bytes (as WaveX's website does); the radio opens a **read-only** link (commands H, V, R, Q; reads only 0x170000–0x1FFFFF) and the page builds a GPX 1.1 file.

## Build

    sudo apt install clang lld llvm gcc-arm-none-eabi nodejs
    ./build_all.sh        # firmware, host tests, index.html with embedded image, web tests

Output: bin/uv-beacon32.bin (loaded by the UV-32 loader at 0x08001000; limit 120 KB / 122,880 bytes), RAM variables ≤ 4 KB as in WaveX's memory plan. Same toolchain and flags as WaveX (clang -Oz, Cortex-M0, freestanding); libgcc provides the soft divide/float helpers.

## Tests

tests/test_core.c (0.3: map pack parsing/CRC/decoding of real packs, tier budgets and overflow guard, satellite formatting, lubber triangle geometry, auto-beacon gate, 4 zones incl. fixed names / rename fallback / quiet suppression, v2->v3 migration and persistence; example positions are fictional, near JO21AA/JO21AB): AX.25/APRS encoding (position, CSE/SPD, /A=, comment + battery, path variants, FCS check value and receiver residue, HDLC round trip through an independent NRZI/unstuffing decoder, stuffing counts), callsign lockout, haversine vs double-precision reference, bearing, arrow, Maidenhead both ways, privacy zones (enter/exit, from grid), Smart Beaconing (first fix, min interval, radius, speed-gated corner pegging incl. wrap-around, standstill, quiet zone, resume), Auto-Sun elevation and day/night at sunrise/sunset, civil time, trip ODO with drift filter and elevation gain/loss, flash layout bounds, refusals below 0x170000, journal wear levelling and torn writes, trip-history ring, GPX ring wrap/restart scan, GPX point format, factory area untouched; 0.2: safe-area clipping, integer compass math and rose rotation, live locator, named zones, config v1→v2 migration through the journal, trip day-counter reset leaving totals intact, every erase/write below 0x170000 refused. tests/test_web.js checks the embedded image, scrambling, loader CRC and that the web page's GPX output equals the firmware's C formatter, plus 0.3 checks of all 65 embedded map packs, tier sizing, 4-state worst case <= 122,880 B, splicing, 5-state cap, map view, satellites, triangle, category menu, 4 zones, auto beacon; static checks: version 0.3, no real locator anywhere, guarded flash commands, all drawing through the safe-area wrappers, every text row inside the margin, a two-line help (≤ 27 characters a line) for every menu item, menu groups, subpages, About page.

**Hardware status**: the previous build booted on a real UV-32; 0.3 keeps the WaveX drivers unchanged but its new screens (incl. the Map view) compile and pass the host tests only, so check the layout on the radio. RF output (deviation, power steps), CSMA thresholds, GPS duty cycling and the screens must be tested on hardware, ideally with a dummy load and the tinySA first.

## External SPI NOR flash map (2 MB chip)

UV-Beacon32 **never erases or writes below 0x170000**: the factory settings, channels and calibration (calibration at 0xF000 / 0xF210, crystal trim at 0xF216), and everything else WaveX or the stock firmware keep there stay untouched. The calibration is only *read* (power table, mic gain, crystal trim). Every erase/program goes through ub_fl_erase / ub_fl_write, which refuse addresses < 0x170000 or ≥ 0x200000, and the board-level functions check again.

| Address | Size | Use |
|---|---|---|
| 0x000000–0x16FFFF | – | factory data, never written |
| 0x170000–0x171FFF | 2 × 4 KB | Settings journal: 512-byte records, magic "BSET", seq, version, length, CRC-16 (16 slots, ping-pong sectors). Config version 3 (340 bytes) since 0.3; version-2 (288 bytes) and version-1 (260 bytes) records are loaded as prefixes, migrated (zones 3/4, auto beacon, compass mode) and saved as version 3 |
| 0x172000–0x173FFF | 2 × 4 KB | Odometer / current trip / parking journal: 128-byte records "BTAT" (64 slots) |
| 0x174000–0x17FFFF | 12 × 4 KB | Saved trip history: 64-byte records "HIST", ring of 768 trips |
| 0x180000–0x1F7FFF | 120 × 4 KB = 480 KB | GPX ring: each sector = 16-byte header ("UBGX", version 1, sector sequence, CRC-16) + 255 points × 16 bytes (UTC, lat, lon, altitude, km/h, flags) = 30,600 points (512 KB before 0.42) |
| 0x1F8000–0x1F9FFF | 2 × 4 KB | Extras journal "BXTR" (0.42): 64-byte records, target locator + packet format |
| 0x1FA000–0x1FFFFF | 6 × 4 KB | GPX route (0.42): 16-byte header "UBRT" (written last) + up to 3,070 points (int32 lat/lon) |

Journals write a record's head last, so a power cut mid-write leaves the previous copy valid; the oldest sector is erased only when the ring comes round to it (wear levelling). This area is the one WaveX 8.5+ uses for its heard log, lists and Studio data: if you go back to WaveX, reload those from wavexradio.com.

## Roadmap (v2)

- **Bluetooth Low Energy (BLE) companion & wireless GPX download**: port the WaveX BLE driver into UV-Beacon32 so the Baofeng UV-32's built-in BLE hardware (already used by WaveX for data links and wireless firmware updates) can connect to Chrome via Web Bluetooth for wireless GPX track downloads and configuration without a K1 cable, pausing GPS briefly while an active transfer runs.

## License

GPL-3.0-or-later (see LICENSE). Contains WaveX code (GPL-3.0), © the WaveX authors, https://wavexradio.com.
