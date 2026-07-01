# GuitarMan M3 Implementation Plan — USB thumb-drive songs + playlists

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Load songs from a USB thumb drive (`/songs`) and auto-advancing playlists (`/playlists`) on the Free Wili 2, merged with the 3 baked-in ROM songs, with crash-safe scroll-rate save and full hot-plug — falling back to ROM-only when no drive is present.

**Architecture:** Port `wili8jam`'s proven native-RP2350 USB host stack (`usb/*`) + FatFS as a single volume (`0:` = USB) beneath a new pure catalog layer (`song_catalog`/`playlist`/`setlist`) that merges ROM literals with scanned USB files. UI (`ui_menu`/`ui_perform`/`ui_nav`) is retargeted from `g_rom_songs[]` to the catalog and gains setlist Prev/Next + end-of-song dwell. Hardware glue (`song_store`) is the only new file that can't be host-tested.

**Tech Stack:** C11, Pico SDK 2.2.0, RP2350B, FatFS R0.15, LVGL 9.2.3, SEGGER RTT, host gcc for unit tests.

## Global Constraints

- Build: `powershell -File tools/build.ps1 -Clean` (ALWAYS `-Clean`; Dropbox rewrites mtimes). Build dir `C:/buildfiles/guitarman`.
- Flash: `Get-Process openocd -EA SilentlyContinue | Stop-Process -Force`, then `powershell -File tools/flash.ps1`.
- Logs: `powershell -File tools/rtt.ps1 -Seconds N` (SEGGER RTT; `DIAG()` macro; RTT printf has **no `%f`** — format floats as ints).
- Host tests: `powershell -File tools/run_host_tests.ps1` (system gcc). New pure logic is host-tested first (TDD).
- Never pass `-DPICO_BOARD` (board is set in CMakeLists to `freewili2`). Sys clock pinned 153.6 MHz. Run from **flash/XIP** (`pico_set_binary_type default`) — LVGL `.text` overflows SRAM; do NOT switch to `copy_to_ram`.
- SRAM is tight: one shared ~90 KB `Song` already exists. New buffers sized deliberately: `SONG_TEXT_MAX = 12*1024`, `CATALOG_MAX_SONGS = 48`, `CATALOG_MAX_PLAYLISTS = 12`.
- FatFS single volume, USB = drive number 0, path prefix `"0:"`. Directories on the drive: `/songs`, `/playlists`.
- Commit per task. Commit messages end with the two trailer lines used across this repo (Co-Authored-By + Claude-Session).
- Reference to port from (read-only): `C:\~prj\Dropbox\vibeProjects\wili8c\wili8jam\` — `src/fw2/usb/*`, `fatfs/*`, `src/fw2/ioexp_pcal6524.c` (hub power), and the boot/scan/poll pattern in `src/main_freewili2.cpp:114-199`.

---

## Task 1: Pure playlist parser (`src/catalog/playlist`)

**Files:**
- Create: `src/catalog/playlist.h`, `src/catalog/playlist.c`
- Test: `tests/host/playlist_test.c`
- Modify: `tools/run_host_tests.ps1` (add the new test build)

**Interfaces:**
- Produces:
```c
#define PLAYLIST_MAX_ENTRIES 48
#define PLAYLIST_NAME_MAX    48
#define PLAYLIST_ENTRY_MAX   24
#define PLAYLIST_DWELL_DEFAULT 4      // seconds, when unset
typedef struct {
    char     name[PLAYLIST_NAME_MAX];              // "" -> caller uses filename
    uint16_t dwell_s;                              // seconds; valid when !dwell_hold
    bool     dwell_hold;                           // true => wait-for-tap (never auto-advance)
    char     entries[PLAYLIST_MAX_ENTRIES][PLAYLIST_ENTRY_MAX]; // bare names, ".txt" stripped
    uint8_t  n;
    bool     truncated;                            // true if entries hit the cap
} Playlist;
// Parse NUL-terminated playlist text. Always succeeds (empty => n==0). Lines:
//   '#'-lead or blank -> ignored; "name:"/"dwell:" (before first entry) -> headers;
//   otherwise an entry (trailing ".txt" stripped, whitespace trimmed).
// dwell values: integer seconds; "0" -> dwell_s=0; "hold" (case-insensitive) -> dwell_hold.
void playlist_parse(const char *text, Playlist *out);
```

- [ ] **Step 1: Write the failing test** — `tests/host/playlist_test.c`:

```c
#include "catalog/playlist.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static Playlist P;
int main(void) {
    // name + dwell + entries, comments, blank lines, .txt stripping
    playlist_parse(
        "# my set\n"
        "name: Friday Gig\n"
        "dwell: 5\n"
        "\n"
        "amazing_grace.txt   # from /songs\n"
        "red_river_valley\n", &P);
    assert(strcmp(P.name, "Friday Gig") == 0);
    assert(P.dwell_hold == false);
    assert(P.dwell_s == 5);
    assert(P.n == 2);
    assert(strcmp(P.entries[0], "amazing_grace") == 0);
    assert(strcmp(P.entries[1], "red_river_valley") == 0);

    // dwell: 0 -> immediate
    playlist_parse("dwell: 0\nx\n", &P);
    assert(P.dwell_hold == false && P.dwell_s == 0 && P.n == 1);

    // dwell: hold -> wait for tap
    playlist_parse("dwell: HOLD\nx\n", &P);
    assert(P.dwell_hold == true && P.n == 1);

    // unset dwell -> default, missing name -> ""
    playlist_parse("only_song.txt\n", &P);
    assert(P.name[0] == '\0');
    assert(P.dwell_hold == false && P.dwell_s == PLAYLIST_DWELL_DEFAULT);
    assert(P.n == 1 && strcmp(P.entries[0], "only_song") == 0);

    // empty input
    playlist_parse("", &P);
    assert(P.n == 0);

    // over-cap truncation
    char big[4096]; int o = 0;
    for (int i = 0; i < PLAYLIST_MAX_ENTRIES + 5; i++) o += sprintf(big + o, "s%d\n", i);
    playlist_parse(big, &P);
    assert(P.n == PLAYLIST_MAX_ENTRIES);
    assert(P.truncated == true);

    printf("playlist_test OK\n");
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails** — Run: `powershell -File tools/run_host_tests.ps1`. Expected: FAIL (playlist.h not found / link error).

- [ ] **Step 3: Write `src/catalog/playlist.h`** (the Interfaces block above, wrapped in include guard `#ifndef CATALOG_PLAYLIST_H`, `#include <stdint.h>`/`<stdbool.h>`).

- [ ] **Step 4: Write `src/catalog/playlist.c`** — minimal line scanner:

```c
#include "catalog/playlist.h"
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

static void trim(char *s) {                       // strip leading/trailing ws in place
    char *p = s; while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
}

void playlist_parse(const char *text, Playlist *out) {
    memset(out, 0, sizeof *out);
    out->dwell_s = PLAYLIST_DWELL_DEFAULT;
    if (!text) return;
    const char *p = text;
    while (*p) {
        char line[256]; int k = 0;
        while (*p && *p != '\n' && k < (int)sizeof line - 1) line[k++] = *p++;
        line[k] = 0;
        if (*p == '\n') p++;
        char *hash = strchr(line, '#'); if (hash) *hash = 0;   // strip trailing comment
        trim(line);
        if (line[0] == 0) continue;
        if (out->n == 0 && strncmp(line, "name:", 5) == 0) {
            char *v = line + 5; trim(v);
            strncpy(out->name, v, PLAYLIST_NAME_MAX - 1);
            continue;
        }
        if (out->n == 0 && strncmp(line, "dwell:", 6) == 0) {
            char *v = line + 6; trim(v);
            if (strcasecmp(v, "hold") == 0) { out->dwell_hold = true; }
            else { out->dwell_hold = false; out->dwell_s = (uint16_t)atoi(v); }
            continue;
        }
        // entry line: strip trailing ".txt"
        size_t l = strlen(line);
        if (l > 4 && strcasecmp(line + l - 4, ".txt") == 0) { line[l - 4] = 0; l -= 4; }
        if (out->n >= PLAYLIST_MAX_ENTRIES) { out->truncated = true; continue; }
        strncpy(out->entries[out->n], line, PLAYLIST_ENTRY_MAX - 1);
        out->n++;
    }
}
```

Note: `strcasecmp` is in `<strings.h>` on POSIX; on the host it's available via `<string.h>`+`_GNU_SOURCE` or `<strings.h>`. Add `#include <strings.h>` if the host build errors.

- [ ] **Step 5: Add the test to `tools/run_host_tests.ps1`** — follow the existing pattern (find how `transport_test`/`song_meta_test` are compiled; add a `playlist_test` entry compiling `tests/host/playlist_test.c src/catalog/playlist.c` with `-I src`).

- [ ] **Step 6: Run tests to verify pass** — Run: `powershell -File tools/run_host_tests.ps1`. Expected: `playlist_test OK` and all prior suites still pass.

- [ ] **Step 7: Commit**
```bash
git add src/catalog/playlist.h src/catalog/playlist.c tests/host/playlist_test.c tools/run_host_tests.ps1
git commit -m "M3: pure playlist-file parser + host tests"
```

---

## Task 2: Pure setlist state (`src/catalog/setlist`)

**Files:**
- Create: `src/catalog/setlist.h`, `src/catalog/setlist.c`
- Test: `tests/host/setlist_test.c`
- Modify: `tools/run_host_tests.ps1`

**Interfaces:**
- Consumes: `Playlist` (Task 1) is NOT consumed here; setlist stores already-resolved catalog indices (resolution happens in ui_nav at open time).
- Produces:
```c
#define SETLIST_MAX 48
typedef enum { SETLIST_END_ADVANCE_NOW, SETLIST_END_COUNTDOWN, SETLIST_END_HOLD } SetlistEndAction;
typedef struct {
    int      idx[SETLIST_MAX];   // catalog indices, in play order
    uint8_t  n;
    uint8_t  pos;                // current position [0, n)
    uint16_t dwell_s;
    bool     dwell_hold;
    bool     active;             // false => standalone song (no playlist)
} Setlist;
void setlist_init_single(Setlist *s);                        // active=false
void setlist_init(Setlist *s, const int *idx, int n, uint16_t dwell_s, bool dwell_hold);
bool setlist_active(const Setlist *s);
int  setlist_current(const Setlist *s);                      // catalog idx, or -1
bool setlist_at_end(const Setlist *s);                       // pos == n-1
bool setlist_next(Setlist *s);                               // advance; false if already at end
bool setlist_prev(Setlist *s);                               // retreat; false if at start
SetlistEndAction setlist_end_action(const Setlist *s, int *countdown_s); // dwell policy
```

- [ ] **Step 1: Write the failing test** — `tests/host/setlist_test.c`:

```c
#include "catalog/setlist.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    Setlist s;
    setlist_init_single(&s);
    assert(!setlist_active(&s));

    int ids[3] = { 5, 2, 9 };
    setlist_init(&s, ids, 3, 5, false);
    assert(setlist_active(&s));
    assert(setlist_current(&s) == 5);
    assert(!setlist_at_end(&s));
    assert(setlist_next(&s) && setlist_current(&s) == 2);
    assert(setlist_next(&s) && setlist_current(&s) == 9);
    assert(setlist_at_end(&s));
    assert(!setlist_next(&s));                 // clamp at end
    assert(setlist_prev(&s) && setlist_current(&s) == 2);
    assert(setlist_prev(&s) && setlist_current(&s) == 5);
    assert(!setlist_prev(&s));                 // clamp at start

    int cd = -1;
    assert(setlist_end_action(&s, &cd) == SETLIST_END_COUNTDOWN && cd == 5);

    setlist_init(&s, ids, 3, 0, false);
    assert(setlist_end_action(&s, &cd) == SETLIST_END_ADVANCE_NOW);

    setlist_init(&s, ids, 3, 4, true);
    assert(setlist_end_action(&s, &cd) == SETLIST_END_HOLD);

    printf("setlist_test OK\n");
    return 0;
}
```

- [ ] **Step 2: Run to verify fail** — `powershell -File tools/run_host_tests.ps1` → FAIL.

- [ ] **Step 3: Write `src/catalog/setlist.h`** (Interfaces block + guard `CATALOG_SETLIST_H`, include `<stdint.h>`/`<stdbool.h>`).

- [ ] **Step 4: Write `src/catalog/setlist.c`**:

```c
#include "catalog/setlist.h"
#include <string.h>

void setlist_init_single(Setlist *s) { memset(s, 0, sizeof *s); s->active = false; }

void setlist_init(Setlist *s, const int *idx, int n, uint16_t dwell_s, bool dwell_hold) {
    memset(s, 0, sizeof *s);
    if (n > SETLIST_MAX) n = SETLIST_MAX;
    for (int i = 0; i < n; i++) s->idx[i] = idx[i];
    s->n = (uint8_t)n; s->pos = 0;
    s->dwell_s = dwell_s; s->dwell_hold = dwell_hold; s->active = (n > 0);
}
bool setlist_active(const Setlist *s) { return s->active; }
int  setlist_current(const Setlist *s) { return (s->active && s->pos < s->n) ? s->idx[s->pos] : -1; }
bool setlist_at_end(const Setlist *s) { return s->active && s->pos + 1 >= s->n; }
bool setlist_next(Setlist *s) { if (!s->active || s->pos + 1 >= s->n) return false; s->pos++; return true; }
bool setlist_prev(Setlist *s) { if (!s->active || s->pos == 0) return false; s->pos--; return true; }
SetlistEndAction setlist_end_action(const Setlist *s, int *countdown_s) {
    if (s->dwell_hold) return SETLIST_END_HOLD;
    if (s->dwell_s == 0) return SETLIST_END_ADVANCE_NOW;
    if (countdown_s) *countdown_s = s->dwell_s;
    return SETLIST_END_COUNTDOWN;
}
```

- [ ] **Step 5: Add test to `tools/run_host_tests.ps1`** (compile `tests/host/setlist_test.c src/catalog/setlist.c`).

- [ ] **Step 6: Run tests** → `setlist_test OK`.

- [ ] **Step 7: Commit**
```bash
git add src/catalog/setlist.h src/catalog/setlist.c tests/host/setlist_test.c tools/run_host_tests.ps1
git commit -m "M3: pure setlist state machine + host tests"
```

---

## Task 3: Song catalog — merged ROM+USB (`src/catalog/song_catalog`)

**Files:**
- Create: `src/catalog/song_catalog.h`, `src/catalog/song_catalog.c`
- Test: `tests/host/song_catalog_test.c`
- Modify: `tools/run_host_tests.ps1`

**Interfaces:**
- Produces:
```c
#define CATALOG_MAX_SONGS     48
#define CATALOG_MAX_PLAYLISTS 12
#define CATALOG_NAME_MAX      24
typedef enum { SRC_ROM, SRC_USB } SongSource;
typedef struct {
    SongSource  src;
    char        name[CATALOG_NAME_MAX];   // rom name, or USB filename w/o dir or ext
    const char *rom_text;                 // SRC_ROM only; NULL for USB
    char        title[48], artist[48];
} CatalogEntry;
typedef struct { char name[48]; char file[CATALOG_NAME_MAX]; } CatalogPlaylist; // display name + filename

// The catalog is a module-global rebuilt on hot-plug. ROM entries are seeded from
// g_rom_songs[]; USB entries/playlists are added by song_store during a scan.
void catalog_reset_rom(void);   // clear, then add all ROM songs (peek title/artist)
bool catalog_add_usb_song(const char *filename, const char *title, const char *artist); // false if full
bool catalog_add_playlist(const char *filename, const char *display_name);              // false if full
int  catalog_song_count(void);
int  catalog_playlist_count(void);
const CatalogEntry    *catalog_song(int i);
const CatalogPlaylist *catalog_playlist(int i);
bool catalog_songs_truncated(void);
bool catalog_playlists_truncated(void);
// Find a song entry by bare name (USB preferred over ROM); -1 if none. Used to
// resolve playlist entries to catalog indices at open time.
int  catalog_find_song(const char *name);
```

Note: `catalog_reset_rom` depends on `g_rom_songs[]`/`g_rom_song_count` (from `songs_rom/song_rom.h`) and `song_peek_meta`. For the host test, provide a tiny stub `song_rom.h`+data OR guard the ROM seed behind the real header. Simplest: the host test calls `catalog_add_usb_song`/`catalog_add_playlist` directly and does NOT call `catalog_reset_rom` (ROM seeding is exercised on-device). Keep `catalog_reset_rom` in the `.c` but compile the test against `song_catalog.c` with a host stub providing `g_rom_songs`/`g_rom_song_count==0` so it links.

- [ ] **Step 1: Write the failing test** — `tests/host/song_catalog_test.c`:

```c
#include "catalog/song_catalog.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

// Host stub for the ROM index so catalog_reset_rom links (0 ROM songs on host).
#include "songs_rom/song_rom.h"
const RomSong g_rom_songs[1];
const int g_rom_song_count = 0;

int main(void) {
    catalog_reset_rom();                       // 0 ROM songs on host
    assert(catalog_song_count() == 0);

    assert(catalog_add_usb_song("red_river_valley", "Red River Valley", "Traditional"));
    assert(catalog_add_usb_song("grace", "Amazing Grace", ""));
    assert(catalog_song_count() == 2);
    assert(catalog_song(0)->src == SRC_USB);
    assert(strcmp(catalog_song(0)->title, "Red River Valley") == 0);

    assert(catalog_find_song("grace") == 1);
    assert(catalog_find_song("nope") == -1);

    assert(catalog_add_playlist("friday", "Friday Gig"));
    assert(catalog_playlist_count() == 1);
    assert(strcmp(catalog_playlist(0)->name, "Friday Gig") == 0);

    // over-cap
    for (int i = 0; i < CATALOG_MAX_SONGS; i++) {
        char nm[8]; sprintf(nm, "x%d", i);
        catalog_add_usb_song(nm, nm, "");
    }
    assert(catalog_song_count() == CATALOG_MAX_SONGS);
    assert(catalog_songs_truncated());

    printf("song_catalog_test OK\n");
    return 0;
}
```

- [ ] **Step 2: Run to verify fail** → FAIL.

- [ ] **Step 3: Write `src/catalog/song_catalog.h`** (Interfaces block; guard `CATALOG_SONG_CATALOG_H`; includes `<stdint.h>`,`<stdbool.h>`).

- [ ] **Step 4: Write `src/catalog/song_catalog.c`** — module-global arrays + logic:

```c
#include "catalog/song_catalog.h"
#include "songs_rom/song_rom.h"
#include "songfmt/song_parse.h"
#include <string.h>

static CatalogEntry    s_songs[CATALOG_MAX_SONGS];
static int             s_nsongs;
static bool            s_songs_trunc;
static CatalogPlaylist s_pls[CATALOG_MAX_PLAYLISTS];
static int             s_npls;
static bool            s_pls_trunc;

static void add_entry(SongSource src, const char *name, const char *rom_text,
                      const char *title, const char *artist) {
    if (s_nsongs >= CATALOG_MAX_SONGS) { s_songs_trunc = true; return; }
    CatalogEntry *e = &s_songs[s_nsongs++];
    memset(e, 0, sizeof *e);
    e->src = src; e->rom_text = rom_text;
    strncpy(e->name, name, CATALOG_NAME_MAX - 1);
    if (title)  strncpy(e->title, title, sizeof e->title - 1);
    if (artist) strncpy(e->artist, artist, sizeof e->artist - 1);
}

void catalog_reset_rom(void) {
    s_nsongs = 0; s_songs_trunc = false; s_npls = 0; s_pls_trunc = false;
    for (int i = 0; i < g_rom_song_count; i++) {
        char t[48], a[48];
        song_peek_meta(g_rom_songs[i].text, t, sizeof t, a, sizeof a);
        add_entry(SRC_ROM, g_rom_songs[i].name, g_rom_songs[i].text,
                  t[0] ? t : g_rom_songs[i].name, a);
    }
}
bool catalog_add_usb_song(const char *filename, const char *title, const char *artist) {
    int before = s_nsongs;
    add_entry(SRC_USB, filename, NULL, title && title[0] ? title : filename, artist);
    return s_nsongs > before;
}
bool catalog_add_playlist(const char *filename, const char *display_name) {
    if (s_npls >= CATALOG_MAX_PLAYLISTS) { s_pls_trunc = true; return false; }
    CatalogPlaylist *p = &s_pls[s_npls++];
    memset(p, 0, sizeof *p);
    strncpy(p->file, filename, CATALOG_NAME_MAX - 1);
    strncpy(p->name, display_name && display_name[0] ? display_name : filename, sizeof p->name - 1);
    return true;
}
int  catalog_song_count(void) { return s_nsongs; }
int  catalog_playlist_count(void) { return s_npls; }
const CatalogEntry    *catalog_song(int i)     { return (i >= 0 && i < s_nsongs) ? &s_songs[i] : 0; }
const CatalogPlaylist *catalog_playlist(int i) { return (i >= 0 && i < s_npls) ? &s_pls[i] : 0; }
bool catalog_songs_truncated(void)     { return s_songs_trunc; }
bool catalog_playlists_truncated(void) { return s_pls_trunc; }
int  catalog_find_song(const char *name) {   // USB preferred over ROM
    int rom_hit = -1;
    for (int i = 0; i < s_nsongs; i++)
        if (strcmp(s_songs[i].name, name) == 0) {
            if (s_songs[i].src == SRC_USB) return i;
            if (rom_hit < 0) rom_hit = i;
        }
    return rom_hit;
}
```

Note: confirm the ROM index type name (`RomSong`/`g_rom_songs`/`g_rom_song_count`) against `src/songs_rom/song_rom.h` and match it exactly in both the test stub and the `.c`.

- [ ] **Step 5: Add test to `tools/run_host_tests.ps1`** (compile `tests/host/song_catalog_test.c src/catalog/song_catalog.c src/songfmt/song_parse.c` with `-I src`).

- [ ] **Step 6: Run tests** → `song_catalog_test OK`.

- [ ] **Step 7: Commit**
```bash
git add src/catalog/song_catalog.h src/catalog/song_catalog.c tests/host/song_catalog_test.c tools/run_host_tests.ps1
git commit -m "M3: merged ROM+USB song catalog + host tests"
```

---

## Task 4: Port USB host stack + FatFS + hub power; wire CMake (compiles, no behavior change)

**Files:**
- Create (copy verbatim from reference, then adjust includes):
  - `src/usb/usb_core.{c,h}`, `usb_hcd.{c,h}`, `usb_hub.{c,h}`, `usb_msc.{c,h}`, `usb_parse.{c,h}` ← `wili8jam/src/fw2/usb/*`
  - `src/storage/fatfs/ff.c`, `ffunicode.c`, `ffsystem.c`, `ff.h`, `ffconf.h`, `diskio.h` ← `wili8jam/fatfs/*`
  - `src/storage/diskio.c` (new, single-volume USB — see below)
- Modify: `src/platform/ioexp_pcal6524.h` (declare `ioexp_hub_power`), `src/platform/ioexp_pcal6524.c` (define it), `CMakeLists.txt`.

**Interfaces:**
- Consumes: `usb_msc.h` API (`usb_msc_init/task/ready/read/write/block_count/block_size/drive_name`).
- Produces: `void ioexp_hub_power(bool on);` and a linkable FatFS (`f_mount`,`f_opendir`,`f_readdir`,`f_open`,`f_read`,`f_write`,`f_close`,`f_unlink`,`f_rename`).

- [ ] **Step 1: Copy the reference files** (Bash):
```bash
S="/c/~prj/Dropbox/vibeProjects/wili8c/wili8jam"; D="/c/~prj/Dropbox/vibeProjects/guitarman"
mkdir -p "$D/src/usb" "$D/src/storage/fatfs"
cp "$S/src/fw2/usb/"*.c "$S/src/fw2/usb/"*.h "$D/src/usb/"
cp "$S/fatfs/ff.c" "$S/fatfs/ffunicode.c" "$S/fatfs/ffsystem.c" "$S/fatfs/ff.h" "$S/fatfs/ffconf.h" "$S/fatfs/diskio.h" "$D/src/storage/fatfs/"
```

- [ ] **Step 2: Fix include paths** — in the copied `src/usb/*.c`, the diskio include was `#include "usb/usb_msc.h"`; usb files include each other by bare name (`#include "usb_msc.h"`) which works because `src/usb` will be an include dir. Verify with grep that no `src/fw2` paths remain: `grep -rn "fw2" src/usb src/storage` (expect none). FatFS `ff.c` includes `"ff.h"`,`"diskio.h"` (bare) — fine.

- [ ] **Step 3: Write `src/storage/diskio.c`** — single USB volume as pdrv 0:

```c
// src/storage/diskio.c — FatFS diskio glue: pdrv 0 = USB mass-storage (only volume).
#include "ff.h"
#include "diskio.h"
#include "usb_msc.h"

DSTATUS disk_status(BYTE pdrv)     { return (pdrv == 0 && usb_msc_ready()) ? 0 : STA_NODISK; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    return usb_msc_read((uint32_t)sector, count, buff) == MSC_OK ? RES_OK : RES_ERROR;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    return usb_msc_write((uint32_t)sector, count, buff) == MSC_OK ? RES_OK : RES_ERROR;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !usb_msc_ready()) return RES_NOTRDY;
    switch (cmd) {
        case CTRL_SYNC:        return RES_OK;
        case GET_SECTOR_COUNT: *(LBA_t *)buff = usb_msc_block_count(); return RES_OK;
        case GET_SECTOR_SIZE:  *(WORD  *)buff = (WORD)usb_msc_block_size(); return RES_OK;
        case GET_BLOCK_SIZE:   *(DWORD *)buff = 1; return RES_OK;
        default:               return RES_PARERR;
    }
}
DWORD get_fattime(void) { return 0; }   // no RTC; fixed timestamp
```

- [ ] **Step 4: Check `ffconf.h`** — ensure `FF_VOLUMES >= 1`, `FF_FS_READONLY 0` (we write), `FF_USE_LFN` matches reference (long filenames), `FF_MAX_SS 512`. If the reference used `FF_MULTI_PARTITION` or extra volumes, that's fine; leave as-is. Confirm `get_fattime` isn't already provided by `ffsystem.c` (if it is, delete the one in `diskio.c` to avoid a duplicate symbol — check with `grep -n get_fattime src/storage/fatfs/*.c`).

- [ ] **Step 5: Add `ioexp_hub_power`** — in `src/platform/ioexp_pcal6524.h` add the declaration `void ioexp_hub_power(bool on);` after `ioexp_commit`. In `src/platform/ioexp_pcal6524.c`, add (mirroring the reference; the shadow array + `ioexp_commit()` already exist — match the existing `s_values`/shadow name):

```c
void ioexp_hub_power(bool on) {
    // Drive HP1_EN + HP2_EN (USB hub port power) high, then commit.
    // NOTE: match the existing shadow-array symbol used by ioexp_commit().
    extern uint8_t /*<shadow>*/;   // replace with the file's actual shadow array
    // s_values[IOEXP_HP1_EN] = on; s_values[IOEXP_HP2_EN] = on; ioexp_commit();
}
```
Read `src/platform/ioexp_pcal6524.c` first to find the shadow array name (the reference uses `s_values`), then write the real two-line body + `ioexp_commit()` and a `DIAG` line.

- [ ] **Step 6: Wire CMake** — in `CMakeLists.txt`, add to `add_executable(guitarman ...)`:
```
    src/usb/usb_core.c
    src/usb/usb_hcd.c
    src/usb/usb_hub.c
    src/usb/usb_msc.c
    src/usb/usb_parse.c
    src/storage/diskio.c
    src/storage/fatfs/ff.c
    src/storage/fatfs/ffunicode.c
    src/storage/fatfs/ffsystem.c
    src/catalog/playlist.c
    src/catalog/setlist.c
    src/catalog/song_catalog.c
    src/storage/song_store.c
```
Add include dirs: `src/usb src/storage src/storage/fatfs src/catalog` to `target_include_directories`. Add `hardware_resets` to `target_link_libraries`. (Keep `pico_set_binary_type(guitarman default)` — flash/XIP.) NOTE: `src/storage/song_store.c` is created in Task 5 — either add it now and stub the file, or add this line in Task 5. Recommended: add all lines now and create an empty `song_store.c` placeholder so the build stays green if Task 5 lands separately; but simplest is to omit `song_store.c` here and add it in Task 5's CMake step.

- [ ] **Step 7: Build** — Run: `powershell -File tools/build.ps1 -Clean`. Expected: links clean (`guitarman.uf2` produced). Fix any missing-include / duplicate-symbol errors (esp. `get_fattime`). Do NOT flash yet.

- [ ] **Step 8: Commit**
```bash
git add src/usb src/storage src/platform/ioexp_pcal6524.c src/platform/ioexp_pcal6524.h CMakeLists.txt
git commit -m "M3: port native USB-host MSC stack + FatFS + hub power (builds, unused)"
```

---

## Task 5: Storage glue — mount/scan/read/save/poll (`src/storage/song_store`)

**Files:**
- Create: `src/storage/song_store.h`, `src/storage/song_store.c`
- Modify: `CMakeLists.txt` (add `src/storage/song_store.c` if not already added in Task 4).

**Interfaces:**
- Consumes: FatFS, `usb_msc_*`, `catalog_*` (Task 3), `song_peek_meta`, `playlist_parse` (Task 1).
- Produces:
```c
void song_store_boot(void);                 // ioexp_hub_power(true); usb_msc_init(); brief settle + first scan
bool song_store_poll(void);                 // pump usb_msc_task(); handle hotplug; returns true if catalog changed
bool song_store_present(void);              // USB volume currently mounted
// Read a USB song file's full text into buf (NUL-terminated). false on error/oversize.
bool song_store_read_song(const char *name, char *buf, int bufsz);
// Read a playlist file's text into a scratch buffer and parse it. false on error.
bool song_store_read_playlist(const char *file, char *scratch, int scratchsz);
// Rewrite the scroll: header of USB song `name` to px (crash-safe tmp+rename). false on any FatFS error.
bool song_store_save_scroll(const char *name, int px);
```

- [ ] **Step 1: Write `src/storage/song_store.h`** (Interfaces block; guard `STORAGE_SONG_STORE_H`; include `<stdbool.h>`).

- [ ] **Step 2: Write `src/storage/song_store.c`** — mirrors `wili8jam/src/main_freewili2.cpp:114-199`, retargeted to the catalog + single volume `0:`:

```c
#include "storage/song_store.h"
#include "catalog/song_catalog.h"
#include "catalog/playlist.h"
#include "songfmt/song_parse.h"
#include "platform/ioexp_pcal6524.h"
#include "platform/diag.h"
#include "usb_msc.h"
#include "ff.h"
#include "pico/stdlib.h"
#include <string.h>
#include <stdio.h>

static FATFS s_fs;
static bool  s_mounted = false;

static bool ends_txt(const char *n) {
    size_t l = strlen(n);
    return l > 4 && strcasecmp(n + l - 4, ".txt") == 0;
}
static void strip_txt(char *n) { size_t l = strlen(n); if (l > 4) n[l - 4] = 0; }

// Read up to bufsz-1 bytes of a file at path into buf (NUL-terminated).
static bool read_file(const char *path, char *buf, int bufsz) {
    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return false;
    UINT br = 0;
    FRESULT fr = f_read(&f, buf, (UINT)(bufsz - 1), &br);
    f_close(&f);
    if (fr != FR_OK) return false;
    buf[br] = 0;
    return true;
}

// Scan /songs and /playlists, filling the catalog (ROM entries already seeded).
static void scan_into_catalog(void) {
    static char peekbuf[2048];   // header-only peek (title/artist)
    DIR d; FILINFO fno;
    if (f_opendir(&d, "0:/songs") == FR_OK) {
        while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
            if (fno.fattrib & AM_DIR) continue;
            if (!ends_txt(fno.fname)) continue;
            char path[80]; snprintf(path, sizeof path, "0:/songs/%s", fno.fname);
            char t[48] = "", a[48] = "";
            if (read_file(path, peekbuf, sizeof peekbuf))
                song_peek_meta(peekbuf, t, sizeof t, a, sizeof a);
            char nm[CATALOG_NAME_MAX]; snprintf(nm, sizeof nm, "%s", fno.fname); strip_txt(nm);
            catalog_add_usb_song(nm, t, a);
        }
        f_closedir(&d);
    }
    if (f_opendir(&d, "0:/playlists") == FR_OK) {
        while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
            if (fno.fattrib & AM_DIR) continue;
            if (!ends_txt(fno.fname)) continue;
            char path[96]; snprintf(path, sizeof path, "0:/playlists/%s", fno.fname);
            Playlist pl; char plbuf[4096];
            char nm[CATALOG_NAME_MAX]; snprintf(nm, sizeof nm, "%s", fno.fname); strip_txt(nm);
            if (read_file(path, plbuf, sizeof plbuf)) { playlist_parse(plbuf, &pl); }
            else { pl.name[0] = 0; }
            catalog_add_playlist(nm, pl.name);
        }
        f_closedir(&d);
    }
    DIAG("scan: %d songs, %d playlists\n", catalog_song_count(), catalog_playlist_count());
}

static void rebuild(void) { catalog_reset_rom(); if (s_mounted) scan_into_catalog(); }

void song_store_boot(void) {
    ioexp_hub_power(true);
    usb_msc_init();
    absolute_time_t deadline = make_timeout_time_ms(1500);
    while (!usb_msc_ready() && absolute_time_diff_us(get_absolute_time(), deadline) > 0) {
        usb_msc_task(); sleep_ms(5);
    }
    if (usb_msc_ready() && f_mount(&s_fs, "0:", 1) == FR_OK) {
        s_mounted = true;
        DIAG("usb drive: [%s] %u blocks\n", usb_msc_drive_name(), (unsigned)usb_msc_block_count());
    } else {
        DIAG("usb: no drive at boot\n");
    }
    rebuild();
}

bool song_store_poll(void) {
    usb_msc_task();
    bool ready = usb_msc_ready();
    if (ready && !s_mounted) {
        if (f_mount(&s_fs, "0:", 1) != FR_OK) return false;
        s_mounted = true; DIAG("usb: inserted [%s]\n", usb_msc_drive_name());
        rebuild(); return true;
    }
    if (!ready && s_mounted) {
        f_unmount("0:"); s_mounted = false; DIAG("usb: removed\n");
        rebuild(); return true;
    }
    return false;
}

bool song_store_present(void) { return s_mounted; }

bool song_store_read_song(const char *name, char *buf, int bufsz) {
    if (!s_mounted) return false;
    char path[80]; snprintf(path, sizeof path, "0:/songs/%s.txt", name);
    return read_file(path, buf, bufsz);
}

bool song_store_read_playlist(const char *file, char *scratch, int scratchsz) {
    if (!s_mounted) return false;
    char path[96]; snprintf(path, sizeof path, "0:/playlists/%s.txt", file);
    return read_file(path, scratch, scratchsz);
}

// Rewrite/insert the "scroll:" header line, crash-safe via tmp file + rename.
bool song_store_save_scroll(const char *name, int px) {
    if (!s_mounted) return false;
    static char io[12 * 1024];
    char path[80]; snprintf(path, sizeof path, "0:/songs/%s.txt", name);
    if (!read_file(path, io, sizeof io)) return false;

    static char out[12 * 1024 + 64]; int o = 0; bool wrote = false;
    const char *p = io;
    while (*p) {
        const char *nl = strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)strlen(p);
        bool is_scroll = (len >= 7 && strncmp(p, "scroll:", 7) == 0);
        bool is_section = (len >= 1 && p[0] == '[');
        if (is_scroll && !wrote) {                     // replace existing scroll:
            o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px); wrote = true;
        } else if (is_section && !wrote) {             // no scroll: yet -> insert before body
            o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px); wrote = true;
            o += snprintf(out + o, sizeof out - o, "%.*s\n", len, p);
        } else {
            o += snprintf(out + o, sizeof out - o, "%.*s%s", len, p, nl ? "\n" : "");
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (!wrote) o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px);  // empty/degenerate file

    char tmp[84]; snprintf(tmp, sizeof tmp, "0:/songs/%s.tmp", name);
    FIL f;
    if (f_open(&f, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT bw = 0; FRESULT fr = f_write(&f, out, (UINT)o, &bw); f_close(&f);
    if (fr != FR_OK || bw != (UINT)o) { f_unlink(tmp); return false; }
    f_unlink(path);
    if (f_rename(tmp, path) != FR_OK) return false;
    DIAG("saved scroll=%d -> %s\n", px, path);
    return true;
}
```

Note: two 12 KB static buffers here are hefty; if the `.map` shows SRAM pressure, share one buffer or shrink to 8 KB (a song file is a few KB). Confirm `f_rename` semantics on FatFS (renames within the same dir; both are `0:/songs/`). Confirm `strcasecmp` availability on-target (Pico newlib has `<strings.h>`; include it).

- [ ] **Step 3: Ensure CMake includes `src/storage/song_store.c`** (added in Task 4 Step 6 or add now). Build: `powershell -File tools/build.ps1 -Clean`. Expected: clean link. Not wired into UI yet, so no behavior change.

- [ ] **Step 4: Commit**
```bash
git add src/storage/song_store.h src/storage/song_store.c CMakeLists.txt
git commit -m "M3: storage glue - mount/scan/read/crash-safe scroll-save/hotplug poll"
```

---

## Task 6: Retarget selector + navigation to the catalog (ROM fallback works)

**Files:**
- Modify: `src/ui/ui_nav.h`, `src/ui/ui_nav.c`, `src/ui/ui_menu.c`, `src/main.c`

**Interfaces:**
- Consumes: `catalog_*`, `song_store_*`, `setlist_*`, `playlist_parse`, existing `song_parse`, `ui_perform_create`.
- Produces (ui_nav.h):
```c
void ui_nav_create(void);
void ui_nav_show_menu(void);
void ui_nav_open_song(int catalog_idx);       // standalone song (no playlist)
void ui_nav_open_playlist(int playlist_idx);   // resolve entries -> setlist, open song 1
void ui_nav_setlist_next(void);                // advance setlist (or return to menu past end)
void ui_nav_setlist_prev(void);
bool ui_nav_setlist_active(void);
const char *ui_nav_setlist_next_title(void);   // for the "Next: X" overlay label ("" if none)
void ui_nav_poll_storage(void);                // called from main loop: refresh menu on hotplug
```

- [ ] **Step 1: Rewrite `src/ui/ui_nav.c`** — catalog + setlist aware. Key logic:
  - `ui_nav_open_song(i)`: `const CatalogEntry *e = catalog_song(i);` if `SRC_ROM` → `song_parse(e->rom_text, &s_song)`. If `SRC_USB` → `song_store_read_song(e->name, g_song_text, sizeof g_song_text)` then `song_parse(g_song_text, &s_song)`. Record `s_cur_is_usb`, `s_cur_name` for scroll-save. `setlist_init_single(&s_set)`. Then `ui_perform_create(&s_song)`.
  - `ui_nav_open_playlist(pi)`: read the playlist file (`song_store_read_playlist(catalog_playlist(pi)->file, buf, sizeof buf)`, `playlist_parse`), resolve each `pl.entries[k]` via `catalog_find_song` into an int list (skip unresolved with a DIAG warning), `setlist_init(&s_set, ids, n, pl.dwell_s, pl.dwell_hold)`, then open `setlist_current`.
  - `ui_nav_setlist_next/prev`: `setlist_next/prev`; if next past end → `ui_nav_show_menu()`; else open the new `setlist_current()` song **without** re-initing the setlist (add an internal `open_current_song()` that parses but keeps `s_set`).
  - `ui_nav_setlist_next_title()`: peek the title of the next entry for the overlay.
  - `ui_nav_poll_storage()`: `if (song_store_poll()) { if (on selector) rebuild the menu list }` — simplest: if poll returns changed and the current screen is the menu, call `ui_nav_show_menu()` to repaint.
  - Add `static char g_song_text[12*1024];` for USB reads. Add scroll-save-on-exit: before leaving a USB song, if `ui_perform` reports a dirty speed, call `song_store_save_scroll`. Expose a getter from ui_perform (Task 7) — for now stub the call.

- [ ] **Step 2: Rewrite `src/ui/ui_menu.c`** — iterate the catalog, not `g_rom_songs[]`:
  - First add a "Playlists" section: for `i` in `catalog_playlist_count()`, a `lv_list` button labeled `catalog_playlist(i)->name` with a distinct symbol (`LV_SYMBOL_LIST`), click → `ui_nav_open_playlist(i)`.
  - Then songs: for `i` in `catalog_song_count()`, button labeled `title  -  artist` (artist optional), click → `ui_nav_open_song(i)`. (Reuse the current label-building code but source fields from `catalog_song(i)` instead of `song_peek_meta`.)

- [ ] **Step 3: Wire `src/main.c`** — after `ft6336_init()/lvgl_port_register_touch()` and before `ui_nav_create()`, call `song_store_boot();`. In the main loop add `ui_nav_poll_storage();` (once per iteration, before/after `lv_timer_handler`). Update the boot banner to `=== GuitarMan M3 boot ===`.

- [ ] **Step 4: Build** — `powershell -File tools/build.ps1 -Clean`. Expected: clean.

- [ ] **Step 5: Flash + RTT smoke (no drive)** — `Stop-Process openocd; flash.ps1; rtt.ps1 -Seconds 8`. Expected RTT: `usb: no drive at boot`, `scan:`/catalog seeded with 3 ROM songs, selector shows 3 songs, opening one scrolls. This verifies **ROM fallback** works with the whole stack linked.

- [ ] **Step 6: Commit**
```bash
git add src/ui/ui_nav.c src/ui/ui_nav.h src/ui/ui_menu.c src/main.c
git commit -m "M3: catalog-driven selector + navigation; storage boot/poll wired (ROM fallback verified)"
```

---

## Task 7: Perform overlay — Prev/Next, end-of-song dwell, scroll-save dirty flag

**Files:**
- Modify: `src/ui/ui_perform.h`, `src/ui/ui_perform.c`

**Interfaces:**
- Consumes: `ui_nav_setlist_active/next/prev/next_title`, `transport_*`.
- Produces (ui_perform.h additions):
```c
bool ui_perform_speed_dirty(void);   // true if speed changed from the loaded default
int  ui_perform_current_speed(void); // current transport speed (int px/s) for saving
```

- [ ] **Step 1: Add Prev/Next buttons** to the overlay, created but hidden unless `ui_nav_setlist_active()`. `Prev` → `ui_nav_setlist_prev()`; `Next` → `ui_nav_setlist_next()`. Show them in `ui_perform_create` based on `ui_nav_setlist_active()`.

- [ ] **Step 2: Track dirty speed** — in `ui_perform_create`, store `s_loaded_speed = song->scroll_default`. In the `−/+` handlers, after `transport_step`, set `s_speed_dirty = (int)transport_speed() != s_loaded_speed`. Implement the two new getters.

- [ ] **Step 3: End-of-song handling** — in `ui_perform_tick`, when the scroll reaches end:
  - If `ui_nav_setlist_active()`: reveal the overlay, show `Next: <ui_nav_setlist_next_title()>`. Query dwell via a new `ui_nav` accessor or have `ui_nav` drive it. Simplest: when at end, call a new `ui_nav_on_song_end()` that reads `setlist_end_action`: `ADVANCE_NOW` → `ui_nav_setlist_next()`; `COUNTDOWN(n)` → start an `lv_timer` that counts down n seconds (updating the label) then `ui_nav_setlist_next()`, cancelled if the user taps; `HOLD` → just leave the overlay up with Next/Prev.
  - If not active: current behavior (stop at end; existing loop-for-verification compile option stays).
  Keep the countdown/label logic in `ui_perform` (LVGL), the policy in `setlist` (pure).

- [ ] **Step 4: Scroll-save on exit** — the `List`/`Next`/`Prev` handlers must, before navigating, invoke save: add to `ui_nav` a helper `ui_nav_maybe_save_speed()` that, if `s_cur_is_usb && ui_perform_speed_dirty()`, calls `song_store_save_scroll(s_cur_name, ui_perform_current_speed())` and shows a toast (`Saved N px/s` or `Save failed - drive removed`). Call it at the top of `ui_nav_show_menu`, `ui_nav_setlist_next`, `ui_nav_setlist_prev`, and `ui_nav_open_song/playlist`. Toast = a small auto-deleting `lv_label` on the top layer.

- [ ] **Step 5: Build** — `powershell -File tools/build.ps1 -Clean`. Expected: clean.

- [ ] **Step 6: Commit**
```bash
git add src/ui/ui_perform.c src/ui/ui_perform.h src/ui/ui_nav.c src/ui/ui_nav.h
git commit -m "M3: perform overlay Prev/Next + end-of-song dwell + scroll-save-on-exit"
```

---

## Task 8: On-device end-to-end verification (needs a thumb drive)

**Files:** none (verification only). Create sample content on a FAT32 thumb drive:
```
/songs/roadhouse.txt     (positional style, with a scroll: header)
/songs/wagon_wheel.txt    (ChordPro style)
/playlists/friday_gig.txt (name:, dwell: 5, mixes a USB song + a ROM song by name)
```

- [ ] **Step 1: No-drive boot** — flash, `rtt.ps1 -Seconds 8`. Confirm `usb: no drive at boot`, selector lists the 3 ROM songs; open one → scrolls. (ROM fallback.)
- [ ] **Step 2: Insert drive** — confirm RTT `usb: inserted [...]`, `scan: N songs, M playlists`; selector live-refreshes to include USB songs + the playlist.
- [ ] **Step 3: Open a USB song** — both fixtures parse + scroll (ChordPro and positional).
- [ ] **Step 4: Scroll-save** — change speed on a USB song, tap List; RTT `saved scroll=NN`; reopen → new speed loads; verify the file on the host PC shows the new `scroll:`.
- [ ] **Step 5: Playlist** — open `Friday Gig` → song 1; reach end → dwell countdown → auto-advance; tap during countdown holds; Prev/Next work; past last → selector.
- [ ] **Step 6: Hot-plug** — pull the drive mid-song → scroll keeps going; save-on-exit toasts `drive removed`; selector returns to ROM-only.
- [ ] **Step 7: Capture** eMeet frames (rotate 180°) for the selector (with USB songs), a USB song scrolling, and the "Next: X" countdown. Update `README.md` status to M3 and note verification.
- [ ] **Step 8: Commit** the README/status update.
```bash
git add README.md
git commit -m "M3: docs - USB thumb-drive songs + playlists complete & verified"
```

---

## Self-Review notes

- **Spec coverage:** USB stack (Task 4), FatFS single volume (Task 4), ROM+USB merge (Task 3+6), `/songs` + `/playlists` scan (Task 5), auto-advance dwell (Task 2+7), Prev/Next (Task 7), crash-safe scroll-save (Task 5+7), full hot-plug (Task 5+6), HP1/HP2 gating (Task 4), memory caps (Tasks 1-3, 5). All spec sections map to a task.
- **Host-tested pure logic:** playlist, setlist, catalog (Tasks 1-3). HW glue (usb/*, diskio, song_store, UI) verified on-device (Tasks 6, 8).
- **Known risks to watch during execution:** exact ROM index symbol names in `song_rom.h`; the ioexp shadow-array symbol name; possible `get_fattime` duplicate; two 12 KB buffers in `song_store` vs SRAM budget (shrink/share if the `.map` complains); `strcasecmp` include (`<strings.h>`).
