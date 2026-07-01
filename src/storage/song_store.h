// src/storage/song_store.h — USB thumb-drive glue: hub power, FatFS mount, scan
// into the catalog, file read, crash-safe scroll-save, and hot-plug poll.
// This is the hardware boundary (FatFS + usb_msc); it is verified on-device only.
#ifndef STORAGE_SONG_STORE_H
#define STORAGE_SONG_STORE_H
#include <stdbool.h>

// Power the hub, init USB host, briefly wait for an already-inserted drive, mount
// it, and do the first catalog scan (ROM songs are always seeded). Call once at boot.
void song_store_boot(void);

// Pump the USB host task and react to hot-plug: on insert mount + rescan, on
// removal unmount + rebuild ROM-only. Returns true if the catalog changed.
bool song_store_poll(void);

// Is the USB volume currently mounted?
bool song_store_present(void);

// Read USB song `name` (bare, no dir/ext) into buf as NUL-terminated text.
// false on error / not mounted / oversize.
bool song_store_read_song(const char *name, char *buf, int bufsz);

// Read USB playlist file `file` (bare) into scratch as NUL-terminated text.
bool song_store_read_playlist(const char *file, char *scratch, int scratchsz);

// Rewrite USB song `name`'s scroll: header to px, crash-safe (tmp file + rename).
// false on any FatFS error (e.g. drive removed).
bool song_store_save_scroll(const char *name, int px);

#endif // STORAGE_SONG_STORE_H
