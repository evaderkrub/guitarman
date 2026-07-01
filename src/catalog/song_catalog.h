// src/catalog/song_catalog.h — merged ROM + USB song/playlist catalog.
// A module-global list rebuilt on hot-plug: ROM songs seeded from g_rom_songs[],
// USB songs/playlists added by song_store during a filesystem scan. The merge/
// order/find logic is pure and host-unit-tested (the USB adds are injected).
#ifndef CATALOG_SONG_CATALOG_H
#define CATALOG_SONG_CATALOG_H
#include <stdint.h>
#include <stdbool.h>

#define CATALOG_MAX_SONGS     48
#define CATALOG_MAX_PLAYLISTS 12
#define CATALOG_NAME_MAX      24

typedef enum { SRC_ROM, SRC_USB } SongSource;

typedef struct {
    SongSource  src;
    char        name[CATALOG_NAME_MAX];   // rom name, or USB filename w/o dir or ".txt"
    const char *rom_text;                 // SRC_ROM only; NULL for USB
    char        title[48], artist[48];
} CatalogEntry;

typedef struct {
    char name[48];                // display name (playlist "name:" or filename)
    char file[CATALOG_NAME_MAX];  // filename w/o dir or ".txt"
} CatalogPlaylist;

void catalog_reset_rom(void);   // clear all, then add every ROM song (peek title/artist)
bool catalog_add_usb_song(const char *filename, const char *title, const char *artist); // false if full
bool catalog_add_playlist(const char *filename, const char *display_name);              // false if full

int  catalog_song_count(void);
int  catalog_playlist_count(void);
const CatalogEntry    *catalog_song(int i);       // NULL if out of range
const CatalogPlaylist *catalog_playlist(int i);   // NULL if out of range
bool catalog_songs_truncated(void);
bool catalog_playlists_truncated(void);

// Find a song entry by bare name (USB preferred over ROM); -1 if none. Used to
// resolve playlist entries to catalog indices at open time.
int  catalog_find_song(const char *name);

#endif // CATALOG_SONG_CATALOG_H
