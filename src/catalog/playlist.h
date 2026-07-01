// src/catalog/playlist.h — pure parser for /playlists/*.txt setlist files.
// No hardware/Pico dependencies (host-unit-tested).
#ifndef CATALOG_PLAYLIST_H
#define CATALOG_PLAYLIST_H
#include <stdint.h>
#include <stdbool.h>

#define PLAYLIST_MAX_ENTRIES   48
#define PLAYLIST_NAME_MAX      48
#define PLAYLIST_ENTRY_MAX     24
#define PLAYLIST_DWELL_DEFAULT 4     // seconds, when the header omits dwell:

typedef struct {
    char     name[PLAYLIST_NAME_MAX];                            // "" -> caller uses filename
    uint16_t dwell_s;                                            // seconds; valid when !dwell_hold
    bool     dwell_hold;                                         // true => wait-for-tap (never auto-advance)
    char     entries[PLAYLIST_MAX_ENTRIES][PLAYLIST_ENTRY_MAX]; // bare song names, ".txt" stripped
    uint8_t  n;
    bool     truncated;                                          // true if entries hit the cap
} Playlist;

// Parse NUL-terminated playlist text. Always succeeds (empty input => n==0).
// Lines: '#'-lead or blank -> ignored; a trailing "# comment" is stripped.
// "name:"/"dwell:" headers are honored only before the first entry. dwell value:
// integer seconds ("0" => immediate), or "hold" (case-insensitive) => dwell_hold.
// Entry lines have any trailing ".txt" stripped and surrounding whitespace trimmed.
void playlist_parse(const char *text, Playlist *out);

#endif // CATALOG_PLAYLIST_H
