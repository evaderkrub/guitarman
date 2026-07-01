// Host tests for lyric_layout: wrapping must keep chords on the wrapped line.
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "ui/lyric_layout.h"

static int has_chord_with(const DispLine *d, int n, const char *needle) {
    for (int i = 0; i < n; i++)
        if (d[i].kind == DL_CHORD && strstr(d[i].text, needle)) return 1;
    return 0;
}

// Regression: a chord sitting exactly on the break space must NOT be dropped.
static void test_chord_on_break_space(void) {
    Row r; memset(&r, 0, sizeof(r));
    r.kind = ROW_CHORD_LYRIC;
    strcpy(r.lyric, "aaaa bbbb cccc");
    r.chords[0].col = 4; strcpy(r.chords[0].text, "X");   // col 4 == the space
    r.nchords = 1;
    DispLine d[16];
    int n = lyric_layout_row(&r, 8, d, 16);
    assert(n > 0);
    assert(has_chord_with(d, n, "X"));      // would be dropped by consume-the-space bug
}

// The wrapped continuation line keeps its chord (a long line that wraps).
static void test_wrapped_keeps_chord(void) {
    Row r; memset(&r, 0, sizeof(r));
    r.kind = ROW_CHORD_LYRIC;
    strcpy(r.lyric, "Come and sit by the river where the tall grasses grow");
    r.chords[0].col = 8;  strcpy(r.chords[0].text, "G");
    r.chords[1].col = 35; strcpy(r.chords[1].text, "D");
    r.chords[2].col = 48; strcpy(r.chords[2].text, "G");   // over "tonight"
    r.nchords = 3;
    DispLine d[24];
    int n = lyric_layout_row(&r, 42, d, 24);
    // It wraps; the last chord (over tonight) must appear on some chord line.
    int chord_lines = 0;
    for (int i = 0; i < n; i++) if (d[i].kind == DL_CHORD) chord_lines++;
    assert(chord_lines >= 2);               // chord row split across the wrap
    assert(has_chord_with(d, n, "G"));
}

// Short line: no wrap, one chord line + one lyric line.
static void test_no_wrap(void) {
    Row r; memset(&r, 0, sizeof(r));
    r.kind = ROW_CHORD_LYRIC;
    strcpy(r.lyric, "hello world");
    r.chords[0].col = 6; strcpy(r.chords[0].text, "C");
    r.nchords = 1;
    DispLine d[8];
    int n = lyric_layout_row(&r, 40, d, 8);
    assert(n == 2);
    assert(d[0].kind == DL_CHORD && d[1].kind == DL_LYRIC);
}

// Instrumental row wraps into chord-only chunks.
static void test_instrumental(void) {
    Row r; memset(&r, 0, sizeof(r));
    r.kind = ROW_CHORD_LYRIC;
    r.lyric[0] = '\0';
    r.chords[0].col = 0;  strcpy(r.chords[0].text, "D");
    r.chords[1].col = 20; strcpy(r.chords[1].text, "G");
    r.nchords = 2;
    DispLine d[8];
    int n = lyric_layout_row(&r, 8, d, 8);
    assert(n >= 1);
    assert(has_chord_with(d, n, "D"));
    assert(has_chord_with(d, n, "G"));      // second chunk
}

int main(void) {
    test_chord_on_break_space();
    test_wrapped_keeps_chord();
    test_no_wrap();
    test_instrumental();
    printf("lyric_layout_test: all passed\n");
    return 0;
}
