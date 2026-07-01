// src/ui/ui_nav.h — top-level navigation: selector <-> perform, catalog + setlist.
// ui_nav owns the merged song catalog (ROM + USB) and the current setlist
// (playlist play order). Song indices are catalog indices (see song_catalog.h).
#ifndef UI_NAV_H
#define UI_NAV_H
#include <stdbool.h>

void ui_nav_create(void);              // build + show the selector (call once at boot)
void ui_nav_show_menu(void);           // save-on-exit if needed, then show the selector

void ui_nav_open_song(int catalog_idx);      // open a standalone song (no playlist)
void ui_nav_open_playlist(int playlist_idx); // resolve a playlist -> setlist, open song 1

void ui_nav_setlist_next(void);        // advance the setlist (or return to menu past the end)
void ui_nav_setlist_prev(void);        // step back in the setlist
bool ui_nav_setlist_active(void);      // true while a playlist is being performed

// End-of-song hook: ui_perform calls this once when the scroll reaches the end.
// ui_nav applies the setlist dwell policy (advance now / countdown / hold / stop).
void ui_nav_on_song_end(void);

// Pump USB storage + refresh the selector on hot-plug. Call once per main loop.
void ui_nav_poll_storage(void);

#endif
