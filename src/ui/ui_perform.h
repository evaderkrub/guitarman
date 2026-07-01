// src/ui/ui_perform.h — the scrolling performance screen + tap-reveal transport.
#ifndef UI_PERFORM_H
#define UI_PERFORM_H
#include "songfmt/song_model.h"

// Build + load the performance screen for `song` (fade transition; the previous
// screen is auto-deleted). Lays each row out as colored per-line labels and
// starts the scroll at the song's default speed via the transport module.
void ui_perform_create(const Song *song);

// Advance the scroll. Call once per main-loop iteration (before lv_timer_handler).
// Inert when the perform screen is not active (e.g. on the selector).
void ui_perform_tick(void);

// True if the scroll speed was changed from the song's loaded default (used to
// decide whether to persist scroll: back to a USB file on exit).
bool ui_perform_speed_dirty(void);

// Current transport speed in whole px/s (for saving).
int ui_perform_current_speed(void);

// Reveal the transport overlay with a "Next: <title>" prompt at end-of-song.
// countdown_s > 0 starts an auto-advance countdown (cancelled if the user taps);
// countdown_s == 0 just holds the prompt until the user taps Next/Prev/List.
void ui_perform_show_next_prompt(const char *next_title, int countdown_s);

#endif
