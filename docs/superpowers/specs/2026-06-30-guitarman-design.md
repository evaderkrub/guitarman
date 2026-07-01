# GuitarMan — Design Spec

**Date:** 2026-06-30
**Author:** Dave Robins (with Claude)
**Target:** Free Wili 2 display processor (RP2350B), Pico SDK 2.2.0, C/C++.

## 1. Purpose

GuitarMan is "karaoke for guitar players." It plays back a song's **lyrics with
chords positioned above them**, auto-scrolling at a user-adjustable rate so a
player can perform hands-free. Songs live in easily-editable text files, are
baked into ROM (firmware flash) and/or loaded from a USB thumb drive. A
metronome can click out the speaker/headphones.

This spec covers the **whole product vision** but scopes the first deliverable
to **Milestone 1 (M1): Display + ROM song scroll** — the core karaoke
experience on real hardware before any USB / touch / button / audio work.

## 2. Hardware (relevant subset)

| Function | Detail |
|---|---|
| MCU | RP2350B @ **153.6 MHz** (vreg 1.15 V), `clk_peri` re-sourced from `clk_sys` |
| Display | ST7796, 480×320 RGB565, **SPI1 + DMA** (DC=8, CS=9, SCLK=10, MOSI=11) |
| Backlight | GPIO25, PWM |
| Touch (M2) | FT6336U, I2C1 (0x38), reset shared with display |
| Buttons (M2) | 14 buttons via UART on GPIO38(tx)/39(rx) |
| USB thumb (M3) | USB host MSC + FatFS, ROM fallback |
| Audio (M4) | NAU88C10 I2S codec, I2C1 addr 0x1A; metronome click |
| Diagnostics | SEGGER RTT over CMSIS-DAP probe (no UART/serial stdio) |

Convention source of truth: the `sensorview`, `wili8jam`, and
`freewili2-fullduplex-audio` reference repos (same author). GuitarMan reuses
their proven infrastructure verbatim where possible.

## 3. Architecture

Mirror the reference repos' layout:

```
guitarman/
├─ CMakeLists.txt              Pico SDK 2.2.0, PICO_BOARD=freewili2 (RP2350B)
├─ pico_sdk_import.cmake       (copied from sensorview)
├─ tools/  build.ps1 flash.ps1 rtt.ps1 gen_rom_songs.ps1
├─ third_party/  lvgl/ (9.2.3)  segger_rtt/
├─ src/
│  ├─ main.c                   init + lv_timer run loop
│  ├─ boards/freewili2.h       Pico board header (copied)
│  ├─ platform/                board.c/h (clocks), backlight_pwm.c/h
│  ├─ display/                 st7796.c/h (SPI1+DMA), font5x7.c/h
│  ├─ lvgl_port/               lvgl_port.c/h, lv_conf.h (UNSCII_16 enabled)
│  ├─ songfmt/                 ← heart of M1, host-testable, no HW deps
│  │   ├─ song_model.h         Song / Section / Row / ChordSpan structs
│  │   └─ song_parse.c/h       text buffer → Song
│  ├─ ui/
│  │   ├─ ui_perform.c/h       scrolling song screen (LVGL)
│  │   └─ theme.h              colors + font choices (one place)
│  └─ songs_rom/               generated: red_river_valley.c (+ song_rom.h index)
├─ songs/                      editable .txt sources (red_river_valley.txt)
└─ tests/host/                 song_parse unit tests (system gcc)
```

`songfmt/` has **zero hardware dependencies** — pure C over a text buffer,
fully unit-tested on the host. This is the riskiest logic (two chord formats,
section reuse, column math) and it is proven without a board.

## 4. Song file format

### 4.1 Header (optional, before first `[section]`)
```
title: Red River Valley
artist: Traditional
key: G
scroll: 18          # default scroll speed in px/sec
```
Unknown keys are ignored (forward compatible). All keys optional.

### 4.2 Sections, definition, and reuse
The body is sections introduced by `[Name]` (e.g. `[Intro]`, `[Verse 1]`,
`[Chorus]`).

- A `[Name]` header **followed by content** *defines* (or redefines) that
  section's body.
- A `[Name]` header **followed immediately by another header or EOF** (empty
  body) *references* the most recent definition of `Name`.
- Repetition: writing `[Chorus]` three times in a row plays it three times.
- Referencing an undefined name → log an RTT warning and skip (no crash).

This lets a chorus be typed once and replayed by name.

### 4.3 Chord styles (auto-detected per song)
Within a defined section, two interchangeable styles are accepted. Detection is
per song: if **any** lyric line contains an inline `[Chord]` bracket, the song
is parsed in ChordPro mode; otherwise a line consisting **solely** of chord
tokens immediately above a lyric line is treated as positional.

- **ChordPro inline:** `I [G]once was lost but [D]now am [G]found`
- **Positional two-line:** a chord-only line directly above its lyric line
  (mirrors the reference PNG).

A chord token matches:
`^[A-G][#b]?(maj|min|m|sus|add|dim|aug|M|7|9|11|13|2|4|5|6|/[A-G][#b]?)*$`

A chord-only line with **no** lyric beneath it (e.g. an intro `D Dsus4 D Dsus4`)
is a valid instrumental row (`lyric=""`).

### 4.4 Canonical model (both styles normalize to this)
```c
typedef struct { uint16_t col; char text[8]; } ChordSpan;   // col = char column
typedef enum { ROW_BLANK, ROW_SECTION, ROW_CHORD_LYRIC } RowKind;
typedef struct {
    RowKind  kind;
    char     lyric[96];        // section title when kind==ROW_SECTION; "" when instrumental
    ChordSpan chords[12];
    uint8_t  nchords;
} Row;

typedef struct { char name[24]; Row rows[64]; uint8_t nrows; } Section;

typedef struct {
    char     title[48], artist[48], key[8];
    uint16_t scroll_default;   // px/sec; default 16 if unset
    Section  defs[32];   uint8_t ndefs;     // each unique section, body stored once
    uint8_t  arrangement[128]; uint8_t narr; // performance order = indices into defs[]
    bool     ok;  char err[64];              // parse status for diagnostics
} Song;
```
- `col` for positional mode = character column of the chord token over the
  monospace lyric. For ChordPro mode = character index in the stripped lyric of
  the character following the `[chord]` bracket.
- The renderer only ever consumes flattened `Row`s; it never knows which file
  style produced them.

### 4.5 Flatten API
```c
// Walk arrangement[] -> defs[].rows[], invoking cb for each Row in play order.
void song_for_each_row(const Song *s, void (*cb)(const Row*, void *ud), void *ud);
```

## 5. Rendering & scroll (LVGL, M1)

LVGL 9.2.3 (matches sensorview). Display 480×320, partial render, ST7796 DMA
flush. The song screen is a custom LVGL screen (not the placeholder pattern):

- **Monospace font:** enable `LV_FONT_UNSCII_16` (8×16, pixel-perfect, 60
  columns across 480 px). Chord and lyric lines both use it so chord columns
  land exactly over their target characters. Font choice centralized in
  `theme.h`.
- **Per-line labels, not recolor markup.** Each display line is its own
  `lv_label` colored by kind. We deliberately avoid LVGL `#RRGGBB#` recolor
  because sharp chords (`F#`) contain a literal `#` that corrupts recolor
  parsing. Per-line labels are F#-safe and keep alignment trivial.
- **Layout:** a `content` object (flex column, `LV_SIZE_CONTENT` height) holds
  all line labels, parented to a screen-sized clip container. Each
  `ROW_CHORD_LYRIC` contributes a chord label (built by placing each chord's
  text at its `col` in a space-padded string) above a lyric label. Section rows
  get an amber header label; blank rows add vertical gap.
- **Theme:** dark background `0x0C0C12`, lyrics white `0xF0F0F0`, chords blue
  `0x5FB0FF`, section headers amber `0xFFC24B`.
- **Smooth scroll engine:** an `lv_timer` advances a `float` offset by
  `speed_pxsec * dt`; each tick calls `lv_obj_set_y(content, -(int)offset)`.
  Constant velocity, sub-pixel accurate. `ui_perform_set_speed(px_per_sec)`
  changes the rate live. At end-of-content the offset wraps back to the top
  (loop) so unattended verification keeps showing motion.

## 6. Milestone 1 scope

**In:** clock/board bring-up, backlight, ST7796 SPI1+DMA + LVGL flush, the
`songfmt` parser, ROM song baking, the perform screen + smooth-scroll engine,
one ROM song (`red_river_valley.txt`) scrolling on the panel.

**Out (later milestones):** USB thumb-drive loading, touch, 14-button UART,
menu/selector screen, audio/metronome, LEDs, haptics.

**Rate control in M1:** there is no input hardware yet, so the engine
auto-scrolls at the song's `scroll:` default. `ui_perform_set_speed()` exists
for M2 to bind to buttons/touch. A compile-time `DEMO_CYCLE_SPEED` option can
slowly cycle the speed so on-camera verification visibly shows variable rate;
default off (steady default speed, loop at end).

## 7. ROM song baking

`tools/gen_rom_songs.ps1` reads `songs/*.txt` and emits
`src/songs_rom/<name>.c` (a `const char <name>_txt[]` string literal) plus
`src/songs_rom/song_rom.h` (an index array `{name, ptr}` and count). The `.txt`
is the single editable source of truth; the generator runs as a manual step (and
can later be a CMake pre-build). M1 bakes `red_river_valley.txt`, populated from the
reference PNG.

## 8. Testing & verification

- **Host unit tests** (`tests/host/`, system gcc, run via
  `tools/run_host_tests.ps1`): header parsing & defaults; section
  define/reference/repeat; undefined-reference handling; ChordPro detection &
  column math; positional detection & column math; instrumental (lyric-less)
  rows; malformed input (no crash, `ok=false`). This is where correctness is
  proven.
- **On-device E2E:** build `-Clean`, flash via OpenOCD/CMSIS-DAP, observe
  `red_river_valley` rendering and scrolling on the panel via the eMeet camera (capture
  two frames seconds apart with ffmpeg dshow; confirm content has scrolled up),
  and read RTT logs for parse status (`song parsed: N rows, M sections`).

## 9. Build / flash / RTT (reuse reference tooling)

```powershell
powershell -File tools/build.ps1 -Clean      # always -Clean (Dropbox mtime quirk)
Get-Process openocd -ErrorAction SilentlyContinue | Stop-Process -Force
powershell -File tools/flash.ps1
powershell -File tools/rtt.ps1 -Seconds 10   # capture logs
```
Build dir: `C:/buildfiles/guitarman`. Toolchain: `~/.pico-sdk` (SDK 2.2.0,
ARM GCC 14.2, OpenOCD 0.12.0+dev). Firmware runs from flash/XIP (LVGL `.text`
is too large to copy to SRAM); SPI1 is independent of the QSPI XIP bus.

## 10. Roadmap (each its own spec → plan → build cycle)

- **M2** — input: 14-button UART decoder + FT6336U touch; song selector menu;
  bind scroll speed + pause to real controls.
- **M3** — USB thumb-drive (TinyUSB MSC + FatFS), `songs/` + `playlists/`
  loading, ROM fallback.
- **M4** — metronome (reuse `freewili2-fullduplex-audio` I2S duplex driver +
  `tone_gen` click), tempo per song, output to speaker/headphones.
- **M5** — polish: WS2812 LEDs (GPIO21, inverted), haptic (GPIO46),
  ambient-light auto-backlight (OPT4001).
