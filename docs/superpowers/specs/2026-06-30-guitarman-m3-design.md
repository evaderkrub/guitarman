# GuitarMan — Milestone 3 Design Spec (USB thumb-drive songs + playlists)

**Date:** 2026-06-30
**Author:** Dave Robins (with Claude)
**Target:** Free Wili 2 (RP2350B), Pico SDK 2.2.0, builds on M1 + M2a.

## 1. Purpose & scope

M3 lets GuitarMan load songs and playlists from a **USB thumb drive**, while
still working with the 3 baked-in ROM songs when no drive is present. It adds
"gig mode": auto-advancing **setlists** (playlists) with a configurable dwell
between songs, and finally lands the deferred **scroll-rate save** — persisting a
changed scroll speed back into a USB song's file (impossible for read-only ROM
songs, which is why it waited for M3).

**In scope:** USB-host mass-storage + FatFS (single volume), a merged ROM+USB
song catalog with ROM fallback, `/songs` + `/playlists` loading, auto-advance
setlists with per-playlist dwell, Prev/Next, crash-safe scroll-rate save, full
hot-plug (insert/remove while running), and HP1/HP2 hub-power gating.

**Out of scope (later milestones):** writing anything other than the `scroll:`
header; creating/editing playlists on-device; per-song dwell; multi-volume /
multi-drive; USB-device (gadget) mode; the M2b 14-button UART (still blocked on
its serial protocol); metronome (M4); LEDs/haptics (M5).

## 2. Key decisions (brainstorming 2026-06-30)

- **USB host stack = reuse `wili8jam`'s.** The reference PICO-8 console for the
  FW2 (`wili8c/wili8jam`) already loads carts from a thumb drive, and it does so
  with its **own compact native-USB host stack** (`src/fw2/usb/{usb_core,
  usb_hcd,usb_hub,usb_msc,usb_parse}.c`) — **not** TinyUSB, despite the original
  roadmap wording "TinyUSB MSC" and despite TinyUSB wrappers also existing in
  that tree. The HCD drives the **RP2350 native USB controller** directly
  (`hardware/structs/usb.h`, DPRAM/SIE), so the port is self-contained (no
  TinyUSB, no Pico-PIO-USB). We port it nearly verbatim — lowest risk, and it
  already handles the FW2's onboard CH334F hub and the HP1/HP2 power gating.
- **ROM songs stay C string literals.** Unlike wili8jam (which put its ROM carts
  on a PSRAM ramdisk volume), GuitarMan keeps the 3 baked-in songs as the
  existing `g_rom_songs[]` flash literals. FatFS therefore has a **single volume**
  (`0:` = USB); there is no ramdisk. The catalog merges "ROM entries" (from
  `g_rom_songs[]`) with "USB entries" (scanned from the drive).
- **Playlists = plain `.txt`, auto-advance setlists.** One song filename per
  line; entries resolve to USB `/songs` first, then fall back to a ROM song of
  that name (a set can mix drive + baked-in songs). A playlist is an ordered
  setlist: opening it plays song 1, and at end-of-song it auto-advances.
- **Dwell configured per-playlist** via a `dwell:` header (seconds), with a
  built-in default. `0` = advance immediately; `hold` = wait for a tap; unset =
  default (4 s). A tap during the countdown holds it.
- **Scroll-rate save = auto on leaving the song**, USB songs only, and only if
  the speed changed. Crash-safe (temp file + rename). A toast confirms.
- **Full hot-plug.** Insert/remove any time; the selector refreshes live. A drive
  pulled mid-performance keeps scrolling (the song is already parsed into SRAM);
  only a pending save fails, with a toast.

## 3. Architecture

M3 adds a **storage layer** beneath the app and a **catalog layer** between the
song sources and the UI. The parser (`songfmt`), renderer (`ui_perform`
drawing), and `transport` stay pure and unchanged.

```
src/usb/            ← ported ~verbatim from wili8jam/src/fw2/usb
  usb_core.c/h        enumeration state machine
  usb_hcd.c/h         RP2350 native USB host controller (DPRAM/SIE)
  usb_hub.c/h         CH334F onboard hub (the FW2 routes the port through it)
  usb_msc.c/h         BOT/SCSI: usb_msc_ready/read/write/block_count/task
  usb_parse.c/h       descriptor parsing
src/storage/
  diskio.c            FatFS pdrv 0 = USB (the only volume)
  fatfs/  ff.c ffconf.h ffunicode.c ffsystem.c   ← FatFS, ported from reference
  song_store.c/h      mount/scan/read-file/write-file + hot-plug poll (HW glue)
src/catalog/
  song_catalog.c/h    merged ROM+USB list; pure merge/sort logic (host-tested)
  playlist.c/h        pure playlist-file parser (host-tested)
  setlist.c/h         pure current-index / next / prev / dwell logic (host-tested)
src/platform/ioexp_pcal6524.c/h   + HP1/HP2 host-power pins + ioexp_hub_power()
src/ui/ui_menu.c/h    selector lists playlists + merged songs; live refresh
src/ui/ui_perform.c/h + Prev/Next, end-of-song dwell countdown, save-on-exit toast
src/ui/ui_nav.c/h     owns catalog + setlist state; open-by-catalog-index
src/main.c            ioexp_hub_power(true); pump usb_msc_task() each loop
```

**Boundaries & rationale.** The three pure modules in `src/catalog/` carry the
new risky logic (merge/order, playlist parsing, setlist/dwell state) and are
host-unit-tested, exactly like `songfmt`/`transport`. `song_store` is the thin,
unavoidable hardware glue (FatFS calls) and is kept as small as possible;
`usb/*` + `diskio` are ported and verified on-device only.

## 4. Storage bring-up (`song_store` + `usb/` + FatFS)

Mirrors wili8jam's proven sequence:

- **Boot:** `ioexp_hub_power(true)` (drives HP1_EN + HP2_EN on the PCAL6524 to
  power the hub port), `usb_msc_init()`. Then pump `usb_msc_task()` from the main
  loop next to `lv_timer_handler()`.
- **Poll (`song_store_poll()`, each frame):** when `usb_msc_ready()` rises →
  `f_mount("0:")`, scan `/songs` and `/playlists`, rebuild the catalog, return
  "changed". When it falls → `f_unmount`, drop USB entries, rebuild ROM-only,
  return "changed". `ui_menu` redraws whenever "changed" (live hot-plug refresh).
- **Boot settle:** wait on a bounded deadline (~1–2 s) for an already-inserted
  drive so the first selector paint already includes USB songs; later plug/unplug
  is handled by the poll.

FatFS `ffconf.h` is ported to match the reference (long-file-name + codepage
settings) so filenames read correctly.

## 5. Catalog model (`song_catalog`)

One entry per song, ROM and USB unified:

```c
typedef enum { SRC_ROM, SRC_USB } SongSource;
typedef struct {
    SongSource  src;
    char        name[24];        // ROM name, or USB filename (no directory)
    const char *rom_text;        // SRC_ROM: pointer into flash literal; NULL for USB
    char        title[48], artist[48];   // peeked at scan time via song_peek_meta
} CatalogEntry;
```

- ROM entries are seeded once from `g_rom_songs[]`. USB entries come from scanning
  `/songs/*.txt`; for each, `song_store` reads enough of the header and calls the
  existing `song_peek_meta()` to fill title/artist — no full parse, no ~90 KB
  `Song` per row (the trick M2a used for the ROM list).
- **Ordering:** playlists first (own small list), then songs — ROM songs then USB
  songs, each alphabetical by title. A USB song whose name matches a ROM song is
  shown as a distinct USB entry (no dedup/override in M3 — predictable; possible
  future polish).
- **Opening a song:** ui_nav asks the catalog for entry `i`. `SRC_ROM` → parse
  directly from `rom_text` into the shared `s_song` (today's path). `SRC_USB` →
  `song_store` reads the file into a static `char g_song_text[SONG_TEXT_MAX]`
  buffer, then `song_parse` into the same `s_song`. Because the whole song lives
  in `s_song` (SRAM) after open, performance/scroll never re-read the drive —
  which is why pulling the drive mid-song is safe.

**Caps & memory:** `SONG_TEXT_MAX = 12 KB` read buffer (a big chart is ~2–4 KB);
`CATALOG_MAX_SONGS = 48`, `CATALOG_MAX_PLAYLISTS = 12`. A `CatalogEntry` is
~144 B → ~7 KB for the song list. All `.bss`, dwarfed by the existing ~90 KB
`Song`. Overflow past a cap is dropped with an RTT warning (never overruns) and
surfaced in the logs.

## 6. Playlists (`playlist`, pure) and setlists (`setlist`, pure)

**Playlist file — `/playlists/*.txt`:**
```
# comments allowed
name: Friday Gig      # optional; falls back to filename
dwell: 5              # optional seconds. 0 = immediate, "hold" = wait-for-tap,
                      #   unset = default (4 s)
amazing_grace.txt     # resolves USB /songs first, then ROM by name
red_river_valley              # ".txt" optional; ROM fallback ok
house_rising_sun.txt
```
`playlist_parse()` yields
`{ char name[48]; uint16_t dwell_s; bool dwell_hold; char entries[N][24]; uint8_t n; }`.
Entry→catalog resolution happens at **open time**, not parse time, so it
re-resolves correctly across hot-plug. Unresolved entries are skipped with an RTT
warning and never abort the set. Over-cap entries are truncated with a warning.

**Setlist state (`setlist`)** — holds the resolved catalog-index list, current
position, and dwell config:
- `setlist_next()/prev()` clamp at ends; `setlist_at_end()`; `setlist_current()`.
- `setlist_end_action()` → `{ADVANCE_NOW, COUNTDOWN(n), HOLD}` (pure policy); ui_nav
  drives the LVGL timer/UI from it.

## 7. End-of-song flow & perform overlay

**When a playlist is active:**
1. Scroll reaches end → stops with the last line ~middle (today's behavior).
2. Overlay reveals `Next: <title>`. Per dwell: `hold` → wait for a Next tap; `0`
   → advance immediately; `n` → countdown "Next: <title> in n…" then auto-advance.
3. A tap **during the countdown** holds it (cancels auto-advance; overlay stays up
   with Prev/Next). Next advances now; Prev re-opens the previous song. Advancing
   past the last song returns to the selector.

**Standalone song (not in a playlist):** keeps today's behavior — stop at end, no
advance (the loop-for-verification stays a compile-time option).

**Overlay layout** grows Prev/Next, shown **only** when a playlist is active:
`[List] [|◁ Prev] [▶/⏸] [−] [<n> px/s] [+] [Next ▷|]`
(Prev/Next hidden for standalone songs). Buttons stay large/tappable; the ~3 s
auto-hide + re-arm-on-tap logic is unchanged. `transport` stays pure
(speed/pause only); setlist/advance logic lives in `setlist` + ui_nav.

## 8. Scroll-rate save (auto on exit, USB only)

- `ui_perform` sets a `speed_dirty` flag when `transport_step` moves the speed off
  the value the song loaded with.
- On **leaving a USB song** (List / Next / Prev / open-another) **and**
  `speed_dirty`: `song_store_save_scroll(path, px)` rewrites the `scroll:` header —
  read the whole file into the read buffer, replace the existing `scroll:` line
  (or insert one in the header block if absent), write to `<name>.tmp`, `f_close`,
  `f_unlink(orig)`, `f_rename(tmp → orig)`. This is **crash-safe**: a yank
  mid-write can't corrupt the original file.
- Toast `Saved 20 px/s` on success; on any FatFS error (e.g. drive gone) toast
  `Save failed — drive removed` and continue. ROM songs never set `speed_dirty`,
  so there is no save path for them.

## 9. Hot-plug

`usb_msc_task()` is pumped every frame; `song_store_poll()` reacts to ready
rising/falling (Section 4). Behavior:
- Boot: ROM songs (+ USB if a drive is present).
- Insert any time: `/songs` + `/playlists` merge into the catalog; selector
  refreshes live.
- Remove any time: USB entries drop, volume unmounts, selector goes ROM-only.
- Pull **while performing a USB song:** scrolling continues (the song is already
  parsed into SRAM); a pending speed-save fails with the drive-removed toast.

## 10. Testing & verification

**Host unit tests (system gcc, `tools/run_host_tests.ps1`) — new pure logic:**
- `playlist_test` — name/dwell parsing (`0`, `hold`, unset→default), `#`
  comments, `.txt`-optional entries, blank lines, over-cap truncation, malformed
  lines skipped.
- `setlist_test` — next/prev clamping, `at_end`, `end_action` per dwell mode,
  single-entry set.
- `song_catalog_test` — merge ROM+USB via a **fake store** (injected entry list,
  no FatFS), ordering (playlists → ROM → USB, alpha by title), cap-overflow drops
  + warning, empty-USB = ROM-only.
- Regression: existing `song_parse`, `rom_parse`, `transport`, `song_meta` suites
  still pass.
- *Not* host-tested (hardware glue, on-device only): `usb/*`, `diskio`,
  `song_store` FatFS calls, the temp-file+rename save.

**On-device E2E (eMeet camera; the mount is 180°, so rotate captures):**
1. **No drive:** boot → selector shows the 3 ROM songs only (fallback); open one →
   scrolls (regression).
2. **Insert drive:** selector live-refreshes to add `/songs` + `/playlists` (RTT:
   `usb msc ready`, `mount ok`, `scan: N songs, M playlists`).
3. **Open a USB song:** parses + scrolls (ChordPro and positional fixtures).
4. **Scroll-save:** change speed on a USB song, leave it, reopen → new `scroll:`
   persisted (confirm on the drive from the host PC; RTT `saved scroll=NN`).
5. **Playlist:** open a setlist → song 1/N; reach end → dwell countdown →
   auto-advance; tap-hold cancels; Prev/Next work; past last → selector.
6. **Hot-plug:** pull the drive mid-song → scroll keeps going, save toast reports
   drive-removed; selector returns to ROM-only.

## 11. Build / flash / RTT

Unchanged workflow (`tools/build.ps1 -Clean`, stop OpenOCD + `tools/flash.ps1`,
`tools/rtt.ps1 -Seconds N`). CMake gains: the `src/usb/*` sources, the FatFS
library (`ff.c`, `ffunicode.c`, `ffsystem.c`, `diskio.c`), the `src/storage` and
`src/catalog` sources, and the USB host controller link deps (confirm during
planning — e.g. `hardware_resets`, and the native USB DPRAM structs; no TinyUSB /
Pico-PIO-USB target). Re-run `tools/gen_rom_songs.ps1` only if ROM fixtures
change (they don't for M3).

## 12. Risks / watch-items

- **USB-host bring-up** is the hard part — de-risked by porting wili8jam's working
  native-USB stack nearly verbatim; verify the exact CMake link libraries during
  planning.
- **SRAM:** the new read buffer + catalog are small vs the ~90 KB `Song`, but
  re-check the `.map` after linking.
- **FatFS config** (`ffconf.h`) ported to match the reference so long filenames /
  codepage behave.
- **Sample content:** add a couple of `/songs` fixtures and one `/playlists`
  fixture to the verification thumb drive (not to the repo/ROM) exercising both
  chord formats + a mixed ROM/USB setlist.
