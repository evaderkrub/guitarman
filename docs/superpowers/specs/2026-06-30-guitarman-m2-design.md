# GuitarMan — Milestone 2a Design Spec (Touch input + selector)

**Date:** 2026-06-30
**Author:** Dave Robins (with Claude)
**Target:** Free Wili 2 (RP2350B), Pico SDK 2.2.0, builds on M1.

## 1. Purpose & scope

M2 adds interactivity. The 14 hardware buttons arrive over a UART (GPIO38/39)
whose serial protocol is **not documented in any reference repo**, so M2 is
split:

- **M2a (this spec):** the **FT6336U touch** path — a song **selector** screen
  and **tap-to-reveal transport controls** (play/pause, speed ±, back-to-list)
  on the performance screen. Touch has a proven driver in `sensorview`.
- **M2b (later, separate spec):** the 14-button UART decoder, once the button
  serial protocol is provided.

Out of scope (later milestones): USB thumb-drive songs/playlists (M3),
metronome (M4), LEDs/haptics (M5).

## 2. Screen flow

```
Boot → SELECTOR  ──tap song──▶  PERFORM (full-screen scroll)
          ▲                          │  tap anywhere → overlay (3s auto-hide)
          └────────── tap [List] ────┘  overlay: [List] [▶/⏸] [−] [speed] [+]
```

## 3. Architecture

Touch is handled natively by LVGL: re-enable the FT6336 input device (the M1
build stripped it), and the menu rows / transport buttons are ordinary LVGL
widgets emitting click events. No bespoke input layer.

New / changed files:
```
src/platform/ioexp_pcal6524.c/h   copied from sensorview (touch reset + I2C1)
src/touch/ft6336.c/h              copied from sensorview (decoder + I2C read)
src/lvgl_port/lvgl_port.c         re-add lvgl_port_register_touch()
src/lvgl_port/lvgl_port.h         re-declare lvgl_port_register_touch()
src/ui/ui_nav.c/h                 navigation controller + ROM song catalog
src/ui/ui_menu.c/h                selector screen (LVGL list)
src/ui/ui_perform.c/h             + tap-reveal overlay, transport, pause, speed
src/ui/transport.c/h              pure speed/pause state machine (host-tested)
src/songfmt/song_parse.c/h        + song_peek_meta()
src/main.c                        init ioexp + i2c + touch; start ui_nav
```

Boundaries:
- **`transport`** — pure (no LVGL): `{float speed; bool paused;}` + step/clamp/
  pause logic, host-unit-tested. `ui_perform` renders its state.
- **`song_peek_meta`** — extracts title/artist from header lines only, so the
  selector lists real names without allocating a ~90 KB `Song` per row.

Touch depends on the PCAL6524 IO-expander (FT6336 reset is shared with the
display via `IOEXP_SCREEN_NRST`) and I2C1 — both from the copied drivers.

## 4. Selector screen (`ui_menu`)

A full-screen LVGL `list`: a "GuitarMan" title bar plus one row per ROM song
showing **`Title — Artist`** (filename fallback when a song has no header). The
list is natively touch-scrollable (ready for longer M3 catalogs). Tapping a row
calls `ui_nav_open_song(i)`.

`ui_nav` owns the catalog: it iterates `g_rom_songs[]`, calling
`song_peek_meta(text, title, artist)` per entry for labels; on selection it
parses that one song into the single shared static `Song` and calls
`ui_perform_create`.

### Seed songs (make the selector real + exercise both formats)
Two public-domain fixtures are added (public-domain lyrics only):
- `songs/amazing_grace.txt` — **ChordPro inline** style.
- `songs/house_rising_sun.txt` — **positional two-line** style.

So the catalog shows three songs and selecting each proves both parser paths.

## 5. Perform overlay & transport

### transport (pure)
- `transport_init(default_speed)` — `speed = default`, `paused = false`.
- `transport_toggle_pause()` — flips `paused`.
- `transport_step(int dir)` — `speed += dir*2` px/s, clamped to **[4, 60]**.
- `transport_effective_speed()` — `paused ? 0.0f : speed`.
- `transport_speed()` — current `speed` (for the label).
- `transport_is_paused()`.

`ui_perform_tick` advances the scroll by `transport_effective_speed()`.

### overlay (LVGL)
Perform screen stays full-screen lyrics. A hidden translucent overlay
(bg opa ~0xC0) holds five large (~64–72 px) buttons:
`[List] [▶/⏸] [−] [<speed> px/s] [+]`.

- A click anywhere reveals the overlay and (re)arms a **3 s** auto-hide
  `lv_timer`; each control tap re-arms it.
- `List` → `ui_nav_show_menu()`. `▶/⏸` → `transport_toggle_pause()` + swap
  glyph. `−`/`+` → `transport_step(∓1)` + update speed label.
- The overlay sits above the scrolling content; taps on it hit buttons, not the
  reveal handler.

Opening a song re-inits transport to that song's default and hides the overlay.
Pause resets per song. End-of-song scroll loops (M1) unless paused.

## 6. Testing & verification

**Host unit tests** (system gcc):
- `transport_test.c` — steps, clamp at 4 and 60, pause→effective 0, resume
  restores speed, default init.
- `song_meta_test.c` — `song_peek_meta` title/artist; missing header → empty;
  header-only; first line is a section.
- Regression: existing `song_parse` + `rom_parse` suites; smoke-parse the two
  new fixtures.

**On-device E2E** (eMeet camera; mount is upside-down so frames read 180°):
1. Boot shows selector with three songs.
2. Tap a song → perform screen scrolls (chords over lyrics).
3. Tap → overlay; `+`×N speeds up; `⏸` stops; `▶` resumes; overlay auto-hides ~3 s.
4. `List` → selector; open a different song → ChordPro (Amazing Grace) and
   positional (House of the Rising Sun) both render.

RTT logs transitions: `open song: <name>`, `pause=1`, `speed=NN`.

## 7. Build / flash / RTT

Unchanged from M1 (`tools/build.ps1 -Clean`, `tools/flash.ps1`,
`tools/rtt.ps1`). CMake gains `hardware_i2c` and the new sources; re-run
`tools/gen_rom_songs.ps1` after adding the two fixtures.
