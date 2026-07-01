# GuitarMan M1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Render `red_river_valley.txt` (lyrics + chords above them) on the Free Wili 2 ST7796 panel, auto-scrolling smoothly at an adjustable rate.

**Architecture:** Reuse the `sensorview` infrastructure verbatim (CMake, Pico SDK, ST7796 SPI1+DMA driver, LVGL 9.2 port, board bring-up, RTT, build/flash scripts). Add a hardware-free song parser (`songfmt`) that normalizes two chord formats into a canonical `Row` model, a ROM-baking step, and an LVGL perform screen that lays each row out as per-line colored labels in a flex column and scrolls the content child by a velocity-accumulator y-offset.

**Tech Stack:** C (C11), Pico SDK 2.2.0, RP2350B @ 153.6 MHz, LVGL 9.2.3, ARM GCC 14.2, OpenOCD/CMSIS-DAP, SEGGER RTT, system gcc for host tests, ffmpeg dshow for camera verification.

## Global Constraints

- Board: `PICO_BOARD=freewili2` (RP2350B). Never pass `-DPICO_BOARD` on the CMake line.
- Sys clock: `BOARD_SYS_CLOCK_KHZ 153600`, vreg 1.15 V, re-source `clk_peri` from `clk_sys`.
- Display: ST7796 480×320 RGB565, SPI1 + DMA, big-endian pixels; always DMA to the panel.
- Diagnostics: SEGGER RTT only (`DIAG(...)`), no UART/USB stdio. RTT printf has no `%f`.
- Build dir: `C:/buildfiles/guitarman`. Always build with `-Clean` (Dropbox mtime quirk).
- Run from flash/XIP (`pico_set_binary_type default`) — LVGL `.text` is too big for SRAM copy.
- Parser code in `src/songfmt/` must compile with plain `gcc -I src` (no Pico headers).
- Colors (theme.h): bg `0x0C0C12`, lyric `0xF0F0F0`, chord `0x5FB0FF`, header `0xFFC24B`.
- Monospace font: `LV_FONT_UNSCII_16` (8×16).

---

### Task 1: Scaffold — copy proven infrastructure from sensorview

**Files:**
- Create (copy verbatim from `../sensorview`): `pico_sdk_import.cmake`,
  `third_party/lvgl/` (whole tree), `third_party/segger_rtt/`,
  `src/boards/freewili2.h`, `src/platform/{board.c,board.h,backlight_pwm.c,backlight_pwm.h}`,
  `src/display/{st7796.c,st7796.h,font5x7.c,font5x7.h}`,
  `src/lvgl_port/{lvgl_port.h,lv_conf.h}`,
  `tools/{flash.ps1,rtt.ps1}`.
- Create (adapted): `tools/build.ps1` (BuildDir → guitarman), `src/lvgl_port/lvgl_port.c`
  (drop touch read cb for M1), `tools/run_host_tests.ps1` (guitarman tests).
- Create: `CMakeLists.txt`.

**Interfaces:**
- Produces: `board_init()`, `board_backlight_set(uint8_t)`; `st7796_init()`,
  `st7796_fill_screen(uint16_t)`, `st7796_flush_area(...)`; `lvgl_port_init(void)`;
  `DIAG(...)`.

- [ ] **Step 1:** Copy the verbatim files/dirs listed above into the guitarman tree.
- [ ] **Step 2:** In `src/lvgl_port/lvgl_port.c`, keep `lvgl_port_init` + `flush_cb` +
  `tick_get_cb`; delete `touch_read_cb` and `lvgl_port_register_touch` (no touch in M1, avoids
  pulling in ft6336/i2c). In `lvgl_port.h` remove the `lvgl_port_register_touch` declaration.
- [ ] **Step 3:** In `src/lvgl_port/lv_conf.h` set `#define LV_FONT_UNSCII_16 1`.
- [ ] **Step 4:** Write `CMakeLists.txt` (project `guitarman`) listing sources:
  `src/main.c`, `src/platform/board.c`, `src/platform/backlight_pwm.c`,
  `src/display/st7796.c`, `src/display/font5x7.c`, `src/lvgl_port/lvgl_port.c`,
  `src/songfmt/song_parse.c`, `src/ui/ui_perform.c`, the generated `src/songs_rom/*.c`,
  `third_party/segger_rtt/SEGGER_RTT.c`, `third_party/segger_rtt/SEGGER_RTT_printf.c`.
  Includes: `src src/lvgl_port src/songfmt src/ui src/songs_rom third_party/segger_rtt`.
  Link: `pico_stdlib hardware_clocks hardware_gpio hardware_spi hardware_dma hardware_irq hardware_pwm lvgl`.
  Set `PICO_BOARD freewili2`, board header dir, LVGL via `LV_CONF_PATH` + `add_subdirectory(third_party/lvgl)`,
  stdio usb/uart off, `pico_set_binary_type default`, `pico_add_extra_outputs`.
- [ ] **Step 5:** Adapt `tools/build.ps1` and `tools/flash.ps1`: BuildDir
  `C:/buildfiles/guitarman`, Elf `C:/buildfiles/guitarman/guitarman.elf`, output name guitarman.
- [ ] **Step 6: Commit** `git add -A && git commit -m "scaffold: reuse sensorview infra for guitarman"`.

(No host test here — this task is verified when Task 7 builds. It is split out because a
reviewer can meaningfully approve the scaffold before any app logic exists.)

---

### Task 2: Song model + parser skeleton (TDD)

**Files:**
- Create: `src/songfmt/song_model.h`, `src/songfmt/song_parse.h`, `src/songfmt/song_parse.c`
- Test: `tests/host/song_parse_test.c`

**Interfaces:**
- Produces:
  - `song_model.h`: `ChordSpan{uint16_t col; char text[8];}`,
    `RowKind{ROW_BLANK,ROW_SECTION,ROW_CHORD_LYRIC}`,
    `Row{RowKind kind; char lyric[96]; ChordSpan chords[12]; uint8_t nchords;}`,
    `Section{char name[24]; Row rows[64]; uint8_t nrows;}`,
    `Song{char title[48],artist[48],key[8]; uint16_t scroll_default; Section defs[32]; uint8_t ndefs; uint8_t arrangement[128]; uint8_t narr; bool ok; char err[64];}`.
  - `song_parse.h`: `bool song_parse(const char *text, Song *out);`
    `int song_is_chord_token(const char *tok);` (1 if token matches chord grammar)
    `void song_for_each_row(const Song*, void(*cb)(const Row*,void*), void*);`

- [ ] **Step 1: Write the failing test** (`tests/host/song_parse_test.c`) — start with header parsing:

```c
#include <assert.h>
#include <string.h>
#include "songfmt/song_parse.h"
static void test_header(void){
    Song s; const char *t = "title: Red River Valley\nartist: Traditional\nkey: G\nscroll: 18\n\n[Verse 1]\nhello\n";
    assert(song_parse(t,&s)); assert(s.ok);
    assert(strcmp(s.title,"Red River Valley")==0);
    assert(strcmp(s.artist,"Traditional")==0);
    assert(strcmp(s.key,"G")==0);
    assert(s.scroll_default==18);
}
int main(void){ test_header(); /* more below */ return 0; }
```

- [ ] **Step 2: Run to verify it fails**
  Run: `gcc -I src tests/host/song_parse_test.c src/songfmt/song_parse.c -o /tmp/spt && /tmp/spt`
  Expected: link/compile FAIL (song_parse not implemented).
- [ ] **Step 3: Implement** `song_parse` header handling + section scaffolding in `song_parse.c`:
  split input into lines; before the first `[...]` parse `key: value` into title/artist/key/scroll
  (default `scroll_default=16`); set `ok=true` on success, fill `err` + `ok=false` on overflow.
- [ ] **Step 4: Run to verify it passes.** Expected: PASS.
- [ ] **Step 5: Commit** `git commit -am "songfmt: header parsing + model"`.

---

### Task 3: Chord-token grammar (TDD)

**Files:** Modify `src/songfmt/song_parse.c`; Test add to `tests/host/song_parse_test.c`.

**Interfaces:** Produces `int song_is_chord_token(const char *tok)`.

- [ ] **Step 1: Failing test** — add and call `test_chord_token`:

```c
static void test_chord_token(void){
    const char *yes[] = {"G","D","A7","Em","Dsus4","F#","Bb","C/G","A7sus4","Cmaj7","G5",0};
    const char *no[]  = {"like","the","Hello","brown,","(verse)","123","",0};
    for(int i=0;yes[i];i++) assert(song_is_chord_token(yes[i]));
    for(int i=0;no[i];i++)  assert(!song_is_chord_token(no[i]));
}
```

- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement** `song_is_chord_token`: first char `A`–`G`; optional `#`/`b`;
  then zero or more of the suffix alternatives `maj|min|m|sus|add|dim|aug|M|7|9|11|13|2|4|5|6`
  or a slash root `/[A-G][#b]?`; reject if any char is left unconsumed or the string is empty.
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit** `git commit -am "songfmt: chord token grammar"`.

---

### Task 4: Section define / reference / repeat (TDD)

**Files:** Modify `src/songfmt/song_parse.c`; Test add cases.

**Interfaces:** Produces populated `defs[]`/`ndefs` + `arrangement[]`/`narr`; `song_for_each_row`.

- [ ] **Step 1: Failing test**:

```c
static int g_rows; static void count_cb(const Row*r,void*u){(void)r;(void)u;g_rows++;}
static void test_reuse(void){
    Song s; const char *t =
      "[Chorus]\nred river valley\n\n[Verse 1]\nfound out\n\n[Chorus]\n\n[Chorus]\n";
    assert(song_parse(t,&s));
    assert(s.ndefs==2);                 // Chorus, Verse 1 (defined once)
    assert(s.narr==4);                  // Chorus, Verse1, Chorus, Chorus
    // arrangement[0] and [2] and [3] all reference the same def index
    assert(s.arrangement[0]==s.arrangement[2]);
    assert(s.arrangement[2]==s.arrangement[3]);
    g_rows=0; song_for_each_row(&s,count_cb,0);
    assert(g_rows>0);
}
```

- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement** the section state machine: on `[Name]` header, peek whether the
  body (until next header/EOF) is empty. Non-empty → find-or-create a def by name, parse rows
  into it, append its index to `arrangement`. Empty → look up an existing def by name; if found
  append its index to `arrangement`, else `DIAG` a warning and skip. Implement `song_for_each_row`
  to walk `arrangement` → `defs[idx].rows`.
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit** `git commit -am "songfmt: section define/reference/repeat"`.

---

### Task 5: Row parsing — ChordPro inline + positional, column math (TDD)

**Files:** Modify `src/songfmt/song_parse.c`; Test add cases.

**Interfaces:** Produces fully-populated `Row` (lyric + chords[].col/text) for both styles.

- [ ] **Step 1: Failing tests**:

```c
static const Row* first_lyric_row(const Song*s){
    const Section*d=&s->defs[s->arrangement[0]];
    for(int i=0;i<d->nrows;i++) if(d->rows[i].kind==ROW_CHORD_LYRIC) return &d->rows[i];
    return 0;
}
static void test_chordpro(void){
    Song s; const char *t="[V]\nI [G]once was lost but [D]now am found\n";
    assert(song_parse(t,&s));
    const Row*r=first_lyric_row(&s); assert(r);
    assert(strcmp(r->lyric,"I once was lost but now am found")==0);
    assert(r->nchords==2);
    assert(r->chords[0].col==2 && strcmp(r->chords[0].text,"G")==0);  // before 'like'
    assert(strcmp(r->chords[1].text,"D")==0);
    assert(r->chords[1].col==19);                                     // before 'now'
}
static void test_positional(void){
    Song s; const char *t="[V]\n   G        D\nhello there world\n";
    assert(song_parse(t,&s));
    const Row*r=first_lyric_row(&s); assert(r);
    assert(strcmp(r->lyric,"hello there world")==0);
    assert(r->nchords==2);
    assert(r->chords[0].col==3 && strcmp(r->chords[0].text,"G")==0);
    assert(r->chords[1].col==12 && strcmp(r->chords[1].text,"D")==0);
}
static void test_instrumental(void){
    Song s; const char *t="[Intro]\nD Dsus4 D Dsus4\n";   // chord-only line, no lyric under it
    assert(song_parse(t,&s));
    const Row*r=first_lyric_row(&s); assert(r);
    assert(r->lyric[0]=='\0'); assert(r->nchords==4);
}
```

- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement** row parsing:
  - Song-level detect: if any body line contains `[A-G...]` inline bracket → ChordPro mode.
  - ChordPro row: scan the line; accumulate lyric chars; on `[..]` capture chord text and record
    a `ChordSpan` whose `col` = current lyric length; continue. Trailing/leading spaces preserved.
  - Positional mode: classify a line as chord-only if every whitespace-separated token is a chord
    token (`song_is_chord_token`). If a chord-only line is followed by a non-chord-only text line,
    emit one `ROW_CHORD_LYRIC` with that lyric and a `ChordSpan` per token at `col` = the token's
    starting character index in the chord line. If a chord-only line is NOT followed by a lyric
    line, emit an instrumental row (`lyric=""`) with the chords at their columns. A plain text line
    with no chord line above → row with `nchords=0`.
  - Cap chords at 12/row, rows at 64/section; ignore overflow beyond caps.
- [ ] **Step 4: Run, expect PASS** (all parser tests).
- [ ] **Step 5: Commit** `git commit -am "songfmt: chordpro + positional row parsing"`.

---

### Task 6: ROM song baking + red_river_valley.txt fixture

**Files:**
- Create: `tools/gen_rom_songs.ps1`
- Create: `src/songs_rom/song_rom.h` + generated `src/songs_rom/red_river_valley.c` (via the tool)
- Modify: `songs/red_river_valley.txt` (fill from the reference PNG)

**Interfaces:** Produces `song_rom.h`: `typedef struct{const char*name;const char*text;}RomSong;`
`extern const RomSong g_rom_songs[]; extern const int g_rom_song_count;`

- [ ] **Step 1:** Fill `songs/red_river_valley.txt` from `songs/a public-domain chart`, using the
  positional two-line style for the intro/instrumental and ChordPro-or-positional for verses
  (pick positional to mirror the PNG), with `[Chorus]` defined once and referenced thereafter.
  Add header `title/artist/key/scroll: 16`.
- [ ] **Step 2:** Write `tools/gen_rom_songs.ps1`: for each `songs/*.txt`, emit
  `src/songs_rom/<name>.c` containing `const char <name>_txt[] = "...";` (C-escaped, `\n` per line)
  and (re)generate `src/songs_rom/song_rom.h` with the `g_rom_songs[]` index + count.
- [ ] **Step 3:** Run it: `powershell -File tools/gen_rom_songs.ps1`. Verify `red_river_valley.c` +
  `song_rom.h` exist and reference `red_river_valley`.
- [ ] **Step 4:** Quick host sanity: compile-parse the baked text —
  `gcc -I src tests/host/rom_parse_smoke.c src/songfmt/song_parse.c src/songs_rom/red_river_valley.c -o /tmp/rps && /tmp/rps`
  where the smoke test parses `g_rom_songs[0].text` and asserts `ok && ndefs>0 && narr>0`.
- [ ] **Step 5: Commit** `git commit -am "songs: ROM baking + red_river_valley fixture"`.

---

### Task 7: Theme + perform screen + scroll engine

**Files:**
- Create: `src/ui/theme.h`, `src/ui/ui_perform.h`, `src/ui/ui_perform.c`

**Interfaces:**
- Consumes: `Song`, `song_for_each_row`; `lv_*`; UNSCII_16 font.
- Produces: `void ui_perform_create(const Song *song);`
  `void ui_perform_set_speed(float px_per_sec);`
  `void ui_perform_tick(void);` (called from main loop or an lv_timer)

- [ ] **Step 1:** `theme.h`: `#define COL_BG 0x0C0C12`, `COL_LYRIC 0xF0F0F0`,
  `COL_CHORD 0x5FB0FF`, `COL_HEADER 0xFFC24B`, `#define PERFORM_FONT &lv_font_unscii_16`.
- [ ] **Step 2:** `ui_perform_create`: create screen (bg COL_BG); create a full-screen clip
  `content` parent and a child `col` with flex column layout, `LV_SIZE_CONTENT` height, x=8,
  start y=320 (so it scrolls up from the bottom). For each row (via `song_for_each_row` into a
  static buffer first, since the cb needs ordered emission):
  - `ROW_SECTION`: one label, font PERFORM_FONT, color COL_HEADER, text `"[name]"`.
  - `ROW_CHORD_LYRIC`: if `nchords>0`, build a space-padded string placing each chord's text at
    its `col`, create a chord label (COL_CHORD); then (if `lyric[0]`) a lyric label (COL_LYRIC).
  - `ROW_BLANK`: a small spacer label (`" "`).
  Store the `col` object + a `float s_offset` + `float s_speed` (init song->scroll_default) +
  content pixel height in static state.
- [ ] **Step 3:** `ui_perform_set_speed(px)`: set `s_speed=px`.
- [ ] **Step 4:** `ui_perform_tick`: compute `dt` from `lv_tick`; `s_offset += s_speed*dt`;
  if `s_offset > content_height` wrap to 0; `lv_obj_set_y(col, 320 - (int)s_offset)`.
- [ ] **Step 5:** Host compile-check is not feasible (LVGL on target only); verified on-device in
  Task 8. **Commit** `git commit -am "ui: perform screen + smooth scroll engine"`.

---

### Task 8: Wire main, build, flash, E2E verify

**Files:** Create `src/main.c`; verify on hardware.

- [ ] **Step 1:** `main.c`: `board_init()`; `DIAG("=== GuitarMan M1 boot ===\n")`;
  `st7796_init()`; `st7796_fill_screen(0x0000)`; `lvgl_port_init()`; parse
  `g_rom_songs[0].text` into a static `Song`; `DIAG("song parsed ok=%d ndefs=%d narr=%d\n",...)`;
  `ui_perform_create(&song)`; `lv_timer_handler()`; `board_backlight_set(1)`; loop:
  `ui_perform_tick(); lv_timer_handler(); sleep_ms(5);`.
- [ ] **Step 2:** Build: `powershell -File tools/build.ps1 -Clean`. Expected: `Build OK -> .../guitarman.uf2`. Fix any compile/link errors.
- [ ] **Step 3:** Run host tests: `powershell -File tools/run_host_tests.ps1`. Expected: all pass.
- [ ] **Step 4:** Flash: `Get-Process openocd -EA SilentlyContinue | Stop-Process -Force; powershell -File tools/flash.ps1`. Expected: "Flashed + reset".
- [ ] **Step 5:** RTT check: `powershell -File tools/rtt.ps1 -Seconds 8`. Expected: boot + `song parsed ok=1 ...`.
- [ ] **Step 6:** Camera E2E: capture two frames ~5 s apart with ffmpeg dshow (EMEET SmartCam),
  view both. Expected: panel shows chords-over-lyrics for "Red River Valley"; the second
  frame's content has visibly scrolled up relative to the first.
- [ ] **Step 7: Commit** `git commit -am "main: wire M1, verified on FW2 hardware"` and write README.

## Self-Review

- **Spec coverage:** header/format (T2,T5), section reuse (T4), chord grammar incl F# (T3),
  ChordPro+positional+instrumental column math (T5), ROM baking + fixture (T6), LVGL perform +
  UNSCII_16 + per-line colored labels + smooth scroll + set_speed (T7), board/display/flash/RTT
  reuse (T1), host tests + camera E2E (T8). All M1 spec sections map to a task.
- **Placeholder scan:** none — test code and implementation guidance are concrete.
- **Type consistency:** `song_parse/song_is_chord_token/song_for_each_row`, `Row/Section/Song`
  fields, and `ui_perform_create/set_speed/tick` names are consistent across tasks and match the spec.
