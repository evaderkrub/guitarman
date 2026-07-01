// src/catalog/song_catalog.c — see song_catalog.h.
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
    e->src = src;
    e->rom_text = rom_text;
    strncpy(e->name, name, CATALOG_NAME_MAX - 1);
    if (title)  strncpy(e->title, title, sizeof e->title - 1);
    if (artist) strncpy(e->artist, artist, sizeof e->artist - 1);
}

void catalog_reset_rom(void) {
    s_nsongs = 0; s_songs_trunc = false;
    s_npls = 0;   s_pls_trunc = false;
    for (int i = 0; i < g_rom_song_count; i++) {
        char t[48], a[48];
        song_peek_meta(g_rom_songs[i].text, t, sizeof t, a, sizeof a);
        add_entry(SRC_ROM, g_rom_songs[i].name, g_rom_songs[i].text,
                  t[0] ? t : g_rom_songs[i].name, a);
    }
}

bool catalog_add_usb_song(const char *filename, const char *title, const char *artist) {
    int before = s_nsongs;
    add_entry(SRC_USB, filename, NULL, (title && title[0]) ? title : filename, artist);
    return s_nsongs > before;
}

bool catalog_add_playlist(const char *filename, const char *display_name) {
    if (s_npls >= CATALOG_MAX_PLAYLISTS) { s_pls_trunc = true; return false; }
    CatalogPlaylist *p = &s_pls[s_npls++];
    memset(p, 0, sizeof *p);
    strncpy(p->file, filename, CATALOG_NAME_MAX - 1);
    strncpy(p->name, (display_name && display_name[0]) ? display_name : filename, sizeof p->name - 1);
    return true;
}

int catalog_song_count(void)     { return s_nsongs; }
int catalog_playlist_count(void) { return s_npls; }
const CatalogEntry    *catalog_song(int i)     { return (i >= 0 && i < s_nsongs) ? &s_songs[i] : 0; }
const CatalogPlaylist *catalog_playlist(int i) { return (i >= 0 && i < s_npls)   ? &s_pls[i]   : 0; }
bool catalog_songs_truncated(void)     { return s_songs_trunc; }
bool catalog_playlists_truncated(void) { return s_pls_trunc; }

int catalog_find_song(const char *name) {   // USB preferred over ROM
    int rom_hit = -1;
    for (int i = 0; i < s_nsongs; i++) {
        if (strcmp(s_songs[i].name, name) == 0) {
            if (s_songs[i].src == SRC_USB) return i;
            if (rom_hit < 0) rom_hit = i;
        }
    }
    return rom_hit;
}
