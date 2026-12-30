# Test scope — v0.52.3

| Check | Result (2026-12-30) |
|---|---|
| v0.52.2 reproducibility check | Unmodified v0.52.2 rebuilt with Debian Clang/LLD 19.1.7 + ARM libgcc 14.2.1 -> **byte-identical** DE (`c011592a...`) and EN (`35053ab9...`) |
| Core host tests (`tests/test_core.c`) | **655 checks, 0 failed** |
| APRS decoder (`tests/check_aprslib.py`) | **5/5 packets decoded** with `aprslib 0.7.2` (Mic-E, compressed, uncompressed, plain ambig=2, Mic-E ambig=2) |
| UI emulator EN (`tests/ui/test_ui.c`) | **567 UI checks, 0 failed** |
| UI emulator DE (`tests/ui/test_ui.c`) | **569 UI checks, 0 failed** |
| Web flasher checks (`tests/test_web.js`) | **374 web checks, 0 failed** |
| Headless browser checks (`tests/test_browser.js`) | **28 browser checks, 0 failed** |
| Screenshot & map route renderer (`tools/render.sh`) | **13 screenshots** rendered in `docs/shots/`; route check passed (58/60 vertices, 57/59 midpoints, 258 route px) |
| Hardware smoke test (DE) | **Passed** on 2026-12-30: USB update, startup image, selected settings retained, About v0.52.3 / Config v5, all 12 symbol choices visible, Car on Tracker and Map in Day/Dark, map labels Z4/Z5, privacy link and one normal APRS position received via an iGate. No live SOS RF transmission. |

Independent PC review reproduced both v0.52.3 BINs byte-for-byte, checked all 12 symbols in three themes and passed 2,193 core/UI/web/browser checks. The final documentation-only correction retains those exact BINs.

Prior v0.52.2 hardware smoke test (DE on one UV-32: USB flash, About v0.52.2, Config v5, map labels Z4–Z6, privacy countdown, minute formatting, BLE read/disconnect) and v0.52.1 checks remain the functional baseline; v0.52.3 adds no new radio features, flash layout changes, or protocol changes.

Known limitations carried forward (tracked separately): startup-image corner markings, brief ~1 s display flicker observed on one radio, FM seek on noise, and detailed energy/motion-wakeup behaviour.
