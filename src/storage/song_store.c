// src/storage/song_store.c — see song_store.h. Mirrors the boot/scan/poll pattern
// proven in wili8jam (single volume "0:" = USB; ROM songs stay C literals).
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
#include <strings.h>   // strcasecmp
#include <stdio.h>

static FATFS s_fs;
static bool  s_mounted = false;

static bool ends_txt(const char *n) {
    size_t l = strlen(n);
    return l > 4 && strcasecmp(n + l - 4, ".txt") == 0;
}
static void strip_txt(char *n) {
    size_t l = strlen(n);
    if (l > 4 && strcasecmp(n + l - 4, ".txt") == 0) n[l - 4] = 0;
}

// Read up to bufsz-1 bytes of the file at `path` into buf (NUL-terminated).
// Returns false on open/read error. Content past bufsz-1 is silently truncated
// (fine for header peeks and typical songs; save has its own size guard).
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

// Scan /songs and /playlists into the catalog (ROM entries already seeded).
static void scan_into_catalog(void) {
    static char peekbuf[2048];   // header-only peek for title/artist
    DIR d;
    FILINFO fno;

    if (f_opendir(&d, "0:/songs") == FR_OK) {
        while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
            if (fno.fattrib & AM_DIR) continue;
            if (!ends_txt(fno.fname)) continue;
            char path[80];
            snprintf(path, sizeof path, "0:/songs/%s", fno.fname);
            char t[48] = "", a[48] = "";
            if (read_file(path, peekbuf, sizeof peekbuf))
                song_peek_meta(peekbuf, t, sizeof t, a, sizeof a);
            char nm[CATALOG_NAME_MAX];
            snprintf(nm, sizeof nm, "%s", fno.fname);
            strip_txt(nm);
            catalog_add_usb_song(nm, t, a);
        }
        f_closedir(&d);
    }

    if (f_opendir(&d, "0:/playlists") == FR_OK) {
        while (f_readdir(&d, &fno) == FR_OK && fno.fname[0]) {
            if (fno.fattrib & AM_DIR) continue;
            if (!ends_txt(fno.fname)) continue;
            char path[96];
            snprintf(path, sizeof path, "0:/playlists/%s", fno.fname);
            static char plbuf[4096];
            Playlist pl;
            if (read_file(path, plbuf, sizeof plbuf)) playlist_parse(plbuf, &pl);
            else                                      pl.name[0] = 0;
            char nm[CATALOG_NAME_MAX];
            snprintf(nm, sizeof nm, "%s", fno.fname);
            strip_txt(nm);
            catalog_add_playlist(nm, pl.name);
        }
        f_closedir(&d);
    }
    DIAG("scan: %d songs, %d playlists\n", catalog_song_count(), catalog_playlist_count());
}

static void rebuild(void) {
    catalog_reset_rom();
    if (s_mounted) scan_into_catalog();
}

void song_store_boot(void) {
    ioexp_hub_power(true);
    usb_msc_init();
    absolute_time_t deadline = make_timeout_time_ms(1500);
    while (!usb_msc_ready() && absolute_time_diff_us(get_absolute_time(), deadline) > 0) {
        usb_msc_task();
        sleep_ms(5);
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
    if (ready && !s_mounted) {                    // inserted
        if (f_mount(&s_fs, "0:", 1) != FR_OK) return false;   // retry next poll
        s_mounted = true;
        DIAG("usb: inserted [%s]\n", usb_msc_drive_name());
        rebuild();
        return true;
    }
    if (!ready && s_mounted) {                     // removed
        f_unmount("0:");
        s_mounted = false;
        DIAG("usb: removed\n");
        rebuild();
        return true;
    }
    return false;
}

bool song_store_present(void) { return s_mounted; }

bool song_store_read_song(const char *name, char *buf, int bufsz) {
    if (!s_mounted) return false;
    char path[80];
    snprintf(path, sizeof path, "0:/songs/%s.txt", name);
    return read_file(path, buf, bufsz);
}

bool song_store_read_playlist(const char *file, char *scratch, int scratchsz) {
    if (!s_mounted) return false;
    char path[96];
    snprintf(path, sizeof path, "0:/playlists/%s.txt", file);
    return read_file(path, scratch, scratchsz);
}

// Rewrite/insert the "scroll:" header line, crash-safe via tmp file + rename. The
// original is only unlinked after the tmp is fully written, so a mid-write yank
// cannot corrupt it. Aborts (false) if the file is larger than our work buffer,
// so we never write back a truncated song.
bool song_store_save_scroll(const char *name, int px) {
    if (!s_mounted) return false;
    static char io[10 * 1024];
    static char out[10 * 1024 + 64];
    char path[80];
    snprintf(path, sizeof path, "0:/songs/%s.txt", name);

    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return false;
    FSIZE_t sz = f_size(&f);
    if (sz > (FSIZE_t)(sizeof io - 1)) { f_close(&f); return false; }  // too big -> refuse
    UINT br = 0;
    FRESULT fr = f_read(&f, io, (UINT)sz, &br);
    f_close(&f);
    if (fr != FR_OK) return false;
    io[br] = 0;

    int o = 0;
    bool wrote = false;
    const char *p = io;
    while (*p) {
        const char *nl = strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)strlen(p);
        bool is_scroll  = (len >= 7 && strncmp(p, "scroll:", 7) == 0);
        bool is_section = (len >= 1 && p[0] == '[');
        if (is_scroll && !wrote) {                        // replace existing scroll:
            o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px);
            wrote = true;
        } else if (is_section && !wrote) {                // no scroll: yet -> insert before body
            o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px);
            wrote = true;
            o += snprintf(out + o, sizeof out - o, "%.*s%s", len, p, nl ? "\n" : "");
        } else {
            o += snprintf(out + o, sizeof out - o, "%.*s%s", len, p, nl ? "\n" : "");
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (!wrote) o += snprintf(out + o, sizeof out - o, "scroll: %d\n", px);  // empty/degenerate file

    char tmp[84];
    snprintf(tmp, sizeof tmp, "0:/songs/%s.tmp", name);
    if (f_open(&f, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT bw = 0;
    fr = f_write(&f, out, (UINT)o, &bw);
    f_close(&f);
    if (fr != FR_OK || bw != (UINT)o) { f_unlink(tmp); return false; }
    f_unlink(path);
    if (f_rename(tmp, path) != FR_OK) return false;
    DIAG("saved scroll=%d -> %s\n", px, path);
    return true;
}
