// src/ui/lyric_layout.h — pure (no-LVGL) word-wrap of a Row into display lines.
// Because the perform font is monospace, the chord row is sliced at the same
// character boundaries as the lyric so chords stay above their letters across
// wraps. Host-unit-tested.
#ifndef LYRIC_LAYOUT_H
#define LYRIC_LAYOUT_H
#include "songfmt/song_model.h"

typedef enum { DL_BLANK, DL_CHORD, DL_LYRIC } DispKind;
typedef struct { DispKind kind; char text[160]; } DispLine;

// Wrap `r` to `maxcols` characters, writing up to `maxout` display lines into
// `out` (a chord line precedes each lyric line when chords fall in its range).
// Returns the number of display lines produced.
int lyric_layout_row(const Row *r, int maxcols, DispLine *out, int maxout);

#endif
