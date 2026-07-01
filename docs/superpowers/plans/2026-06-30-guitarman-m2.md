# GuitarMan M2a Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement task-by-task. Steps use checkbox (`- [ ]`) syntax.

**Goal:** Add a touch song-selector and tap-to-reveal transport controls (play/pause, speed ±, back-to-list) to GuitarMan, built on M1.

**Architecture:** Touch via LVGL's FT6336 indev (re-enabled). A `ui_nav` controller switches between an LVGL-list selector and the perform screen. Perform gains a hidden overlay of large buttons revealed on tap (3 s auto-hide). A pure `transport` module holds speed/pause; `ui_perform_tick` reads its effective speed. `song_peek_meta` lets the selector show titles without full parses.

**Tech Stack:** C11, Pico SDK 2.2.0, LVGL 9.2.3, FT6336U + PCAL6524 over I2C1, host gcc tests, OpenOCD/RTT, ffmpeg camera.

## Global Constraints

- Reuse sensorview drivers verbatim where copied (`ft6336`, `ioexp_pcal6524`).
- Touch bring-up order: `board_init → ioexp_init → st7796_init → fill → lvgl_port_init → ft6336_init → lvgl_port_register_touch → ui_nav_create`.
- `transport` and `song_peek_meta` are pure C (compile with `gcc -I src`, no Pico headers) and host-tested.
- Speed: step ±2 px/s, clamp [4, 60]. Overlay auto-hide 3000 ms.
- Colors/font from `theme.h`. Build dir `C:/buildfiles/guitarman`, always `-Clean` before HW verify.
- Public-domain song lyrics only for new fixtures.

---

### Task 1: transport module (pure, TDD)

**Files:** Create `src/ui/transport.c`, `src/ui/transport.h`; Test `tests/host/transport_test.c`.

**Interfaces — Produces:**
`void transport_init(float default_speed);` `void transport_toggle_pause(void);`
`void transport_step(int dir);` `float transport_effective_speed(void);`
`float transport_speed(void);` `bool transport_is_paused(void);`

- [ ] **Step 1: Failing test** `tests/host/transport_test.c`:

```c
#include <assert.h>
#include "ui/transport.h"
int main(void){
    transport_init(18.0f);
    assert(transport_speed()==18.0f);
    assert(!transport_is_paused());
    assert(transport_effective_speed()==18.0f);
    transport_toggle_pause();
    assert(transport_is_paused());
    assert(transport_effective_speed()==0.0f);
    transport_toggle_pause();
    assert(transport_effective_speed()==18.0f);
    transport_step(+1); assert(transport_speed()==20.0f);   // +2
    transport_step(-1); transport_step(-1); assert(transport_speed()==16.0f);
    for(int i=0;i<50;i++) transport_step(-1); assert(transport_speed()==4.0f);   // clamp lo
    for(int i=0;i<50;i++) transport_step(+1); assert(transport_speed()==60.0f);  // clamp hi
    return 0;
}
```

- [ ] **Step 2:** Run `gcc -I src tests/host/transport_test.c src/ui/transport.c -o /tmp/tt && /tmp/tt` → FAIL (no impl).
- [ ] **Step 3:** Implement `transport.c` with a file-static `{float speed; bool paused;}`; step adds `dir*2` and clamps to [4,60]; effective returns `paused?0:speed`.
- [ ] **Step 4:** Run → PASS.
- [ ] **Step 5: Commit** `git commit -am "ui: pure transport module (speed/pause), host-tested"`.

---

### Task 2: song_peek_meta (pure, TDD)

**Files:** Modify `src/songfmt/song_parse.c`, `src/songfmt/song_parse.h`; Test `tests/host/song_meta_test.c`.

**Interfaces — Produces:**
`void song_peek_meta(const char *text, char *title, int tsz, char *artist, int asz);`
(Fills title/artist from header `key: value` lines before the first `[section]`; empty strings when absent.)

- [ ] **Step 1: Failing test**:

```c
#include <assert.h>
#include <string.h>
#include "songfmt/song_parse.h"
int main(void){
    char t[48],a[48];
    song_peek_meta("title: Amazing Grace\nartist: Trad.\n\n[V]\nx\n", t,48,a,48);
    assert(!strcmp(t,"Amazing Grace") && !strcmp(a,"Trad."));
    song_peek_meta("[V]\nx\n", t,48,a,48);            // no header
    assert(t[0]=='\0' && a[0]=='\0');
    song_peek_meta("title: Only Title\n", t,48,a,48); // header only
    assert(!strcmp(t,"Only Title") && a[0]=='\0');
    return 0;
}
```

- [ ] **Step 2:** Run `gcc -I src tests/host/song_meta_test.c src/songfmt/song_parse.c -o /tmp/sm && /tmp/sm` → FAIL.
- [ ] **Step 3:** Implement `song_peek_meta`: scan lines until the first section header (reuse the existing `is_section_header` logic pattern); parse `title:`/`artist:`; copy trimmed values bounded by sizes; init outs to "".
- [ ] **Step 4:** Run → PASS. Also re-run `tools/run_host_tests.ps1` (regression).
- [ ] **Step 5: Commit** `git commit -am "songfmt: song_peek_meta for selector labels"`.

---

### Task 3: Two public-domain ROM fixtures

**Files:** Create `songs/amazing_grace.txt` (ChordPro), `songs/house_rising_sun.txt` (positional); regenerate `src/songs_rom/*`.

- [ ] **Step 1:** Write `songs/amazing_grace.txt` with header + ChordPro inline body (public-domain lyrics), e.g. `A[G]mazing [G7]grace how [C]sweet the [G]sound`.
- [ ] **Step 2:** Write `songs/house_rising_sun.txt` with header + positional two-line body (public-domain traditional lyrics; chords Am/C/D/F/E).
- [ ] **Step 3:** Run `powershell -File tools/gen_rom_songs.ps1`; verify `g_rom_song_count == 3` and new `.c` files exist.
- [ ] **Step 4:** Extend `tools/run_host_tests.ps1` rom smoke (or add asserts) to parse all three; run `tools/run_host_tests.ps1` → all pass.
- [ ] **Step 5: Commit** `git commit -am "songs: add Amazing Grace (chordpro) + House of the Rising Sun (positional)"`.

---

### Task 4: Re-enable touch (ioexp + ft6336 + lvgl indev)

**Files:** Copy `src/platform/ioexp_pcal6524.{c,h}`, `src/touch/ft6336.{c,h}` from sensorview; modify `src/lvgl_port/lvgl_port.{c,h}`, `CMakeLists.txt`, `src/main.c`. Test `tests/host/ft6336_decode_test.c` (copy from sensorview).

**Interfaces — Produces:** `lvgl_port_register_touch(void)`; touch feeding LVGL pointer events.

- [ ] **Step 1:** Copy the four driver files. Add to `CMakeLists.txt`: sources `src/platform/ioexp_pcal6524.c`, `src/touch/ft6336.c`; link `hardware_i2c`; include dir `src/touch`.
- [ ] **Step 2:** Re-add to `lvgl_port.c` the `touch_read_cb` + `lvgl_port_register_touch()` (from sensorview's version) and re-declare in `lvgl_port.h`.
- [ ] **Step 3:** Update `main.c` order: `board_init(); ioexp_init(); st7796_init(); st7796_fill_screen(0); lvgl_port_init(); ft6336_init(); lvgl_port_register_touch(); ui_nav_create();` then first frame + backlight + loop (`ui_perform_tick(); lv_timer_handler(); sleep_ms(5);`).
- [ ] **Step 4:** Host test: `gcc -I src tests/host/ft6336_decode_test.c src/touch/ft6336.c -o /tmp/ft && /tmp/ft` → PASS (decode is pure; `#ifdef PICO_BUILD` guards hardware).
- [ ] **Step 5: Commit** `git commit -am "touch: re-enable ft6336 + ioexp + lvgl indev"`. (Builds verified in Task 7.)

---

### Task 5: ui_nav + selector screen (ui_menu)

**Files:** Create `src/ui/ui_nav.{c,h}`, `src/ui/ui_menu.{c,h}`; add to CMake.

**Interfaces:**
- `ui_nav.h` — `void ui_nav_create(void);` `void ui_nav_open_song(int idx);` `void ui_nav_show_menu(void);`
- `ui_menu.h` — `lv_obj_t *ui_menu_create(void);` (builds the list; row click → `ui_nav_open_song(i)`).

- [ ] **Step 1:** `ui_menu_create`: full-screen screen (bg COL_BG); title label "GuitarMan" (amber, montserrat_24); an `lv_list`. For each `g_rom_songs[i]`, call `song_peek_meta`; add a list button labeled `"Title - Artist"` (or the filename if title empty); attach a click cb passing `i` that calls `ui_nav_open_song(i)`.
- [ ] **Step 2:** `ui_nav`: static `Song g_song;` and a menu screen handle. `ui_nav_create` builds + loads the menu. `ui_nav_open_song(i)`: `song_parse(g_rom_songs[i].text, &g_song); DIAG("open song: %s\n", g_rom_songs[i].name); ui_perform_create(&g_song);`. `ui_nav_show_menu()`: rebuild/reload the menu screen.
- [ ] **Step 3:** `main.c` calls `ui_nav_create()` (replacing the M1 direct `ui_perform_create`).
- [ ] **Step 4:** Build check happens in Task 7. **Commit** `git commit -am "ui: nav controller + touch song selector"`.

---

### Task 6: Perform overlay + transport wiring

**Files:** Modify `src/ui/ui_perform.{c,h}`; uses `transport`, `ui_nav`.

**Interfaces — Produces (ui_perform.h):** unchanged `ui_perform_create/tick`; internal overlay.

- [ ] **Step 1:** In `ui_perform_create`, after building the scroll content: `transport_init(song->scroll_default)`. Create a hidden overlay container (full width, ~80 px tall, bottom-aligned, bg COL_BG opa 0xC0) with five buttons `[List] [>||] [-] [<speed>] [+]` (each ~64 px tall, montserrat_16 labels). Add `LV_OBJ_FLAG_HIDDEN`.
- [ ] **Step 2:** Reveal logic: add a `LV_EVENT_CLICKED` cb on `s_scr` that clears HIDDEN on the overlay and (re)starts a one-shot `lv_timer` (3000 ms) whose cb re-adds HIDDEN. Helper `arm_overlay()` shared by all button cbs.
- [ ] **Step 3:** Button cbs: `List` → `ui_nav_show_menu()`; `>||` → `transport_toggle_pause()`, set its label to play/pause glyph; `-`/`+` → `transport_step(∓1)`, update the speed label text (`"%d px/s"`); all call `arm_overlay()`.
- [ ] **Step 4:** Change `ui_perform_tick` to advance by `transport_effective_speed()` instead of the local `s_speed`. Remove the now-unused `s_speed`/`ui_perform_set_speed` (or keep set_speed delegating to nothing — prefer removing; update header).
- [ ] **Step 5:** Build check in Task 7. **Commit** `git commit -am "ui: perform tap-reveal overlay + transport controls"`.

---

### Task 7: Build, flash, E2E verify

**Files:** verify on hardware.

- [ ] **Step 1:** `powershell -File tools/run_host_tests.ps1` → all pass.
- [ ] **Step 2:** `powershell -File tools/build.ps1 -Clean` → `Build OK`. Fix compile/link (watch SRAM; the extra screens are LVGL objects, modest). If `.bss` tight, the `Song` caps from M1 already apply.
- [ ] **Step 3:** Flash: `Get-Process openocd -EA SilentlyContinue | Stop-Process -Force; powershell -File tools/flash.ps1`.
- [ ] **Step 4:** RTT: `tools/rtt.ps1 -Seconds 8` → boot + `ft6336: init ok` + (after a tap) `open song:`.
- [ ] **Step 5:** Camera E2E (mount is upside-down): record a clip; extract frames showing (a) the three-song selector, (b) a song scrolling, (c) overlay visible after a tap. Confirm rendering. Because touch can't be driven unattended, capture at least the selector + a perform screen; note in the report that live touch interaction needs a human (or document RTT-confirmed transitions if a tap is performed).
- [ ] **Step 6: Commit** `git commit -am "M2a: touch selector + transport verified"`; update README + memory.

## Self-Review

- **Spec coverage:** transport (T1), song_peek_meta (T2), seed songs/both formats (T3), touch re-enable+order (T4), selector+nav (T5), overlay+transport wiring (T6), tests+E2E (T7). All M2a spec sections map to a task.
- **Placeholder scan:** concrete test + impl guidance throughout.
- **Type consistency:** `transport_*`, `song_peek_meta`, `ui_nav_*`, `ui_menu_create`, `ui_perform_create/tick` names consistent across tasks and spec.
- **Note:** unattended camera verification can show the selector and perform/overlay states, but cannot physically tap; live touch confirmation may need the user. Flagged in T7.
