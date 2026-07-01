// src/songfmt/song_parse.h — parse an editable song text buffer into a Song.
// Pure C, no hardware/Pico dependencies (host-unit-tested).
#ifndef SONG_PARSE_H
#define SONG_PARSE_H
#include "songfmt/song_model.h"

// Parse NUL-terminated `text` into `out`. Returns out->ok. On structural
// overflow sets out->ok=false and fills out->err. Never reads past the NUL.
bool song_parse(const char *text, Song *out);

// 1 if `tok` is a valid chord token (e.g. "G","A7","Em","Dsus4","F#","C/G").
int song_is_chord_token(const char *tok);

// Cheaply read just the header's title/artist (for selector labels) without a
// full parse. Outputs are NUL-terminated, bounded by tsz/asz, and set to "" when
// the key is absent. Scans only the lines before the first [section].
void song_peek_meta(const char *text, char *title, int tsz, char *artist, int asz);

// Walk the arrangement in performance order, invoking cb for each Row.
void song_for_each_row(const Song *s, void (*cb)(const Row *, void *ud), void *ud);

#endif
