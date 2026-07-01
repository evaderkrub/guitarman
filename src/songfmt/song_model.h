// src/songfmt/song_model.h — canonical, hardware-free song model.
// Both supported file styles (ChordPro inline + positional two-line) normalize
// to this. The renderer only ever consumes flattened Rows.
#ifndef SONG_MODEL_H
#define SONG_MODEL_H
#include <stdint.h>
#include <stdbool.h>

// Limits (sized for the FW2 SRAM budget; overflow is clamped, never overruns).
// The Song struct is fixed-size .bss, so these directly set its footprint
// (~90 KB at these values). Bump cautiously.
#define SONG_MAX_CHORD_LEN   8     // incl NUL; e.g. "A7sus4"
#define SONG_MAX_LYRIC       80    // incl NUL
#define SONG_MAX_NAME        20    // section name, incl NUL
#define SONG_MAX_ROW_CHORDS  10
#define SONG_MAX_SEC_ROWS    32
#define SONG_MAX_DEFS        16
#define SONG_MAX_ARR         96

typedef struct {
    uint16_t col;                  // character column over the lyric (monospace)
    char     text[SONG_MAX_CHORD_LEN];
} ChordSpan;

typedef enum { ROW_BLANK, ROW_SECTION, ROW_CHORD_LYRIC } RowKind;

typedef struct {
    RowKind   kind;
    char      lyric[SONG_MAX_LYRIC];   // section title when ROW_SECTION; "" when instrumental
    ChordSpan chords[SONG_MAX_ROW_CHORDS];
    uint8_t   nchords;
} Row;

typedef struct {
    char    name[SONG_MAX_NAME];
    Row     rows[SONG_MAX_SEC_ROWS];
    uint8_t nrows;
} Section;

typedef struct {
    char     title[48], artist[48], key[8];
    uint8_t  capo;                     // capo fret (0 = none)
    uint16_t scroll_default;           // px/sec; default 16 if unset
    Section  defs[SONG_MAX_DEFS];      // each unique section, body stored once
    uint8_t  ndefs;
    uint8_t  arrangement[SONG_MAX_ARR];// performance order = indices into defs[]
    uint8_t  narr;
    bool     ok;
    char     err[64];
} Song;

#endif
