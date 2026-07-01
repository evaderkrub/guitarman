// src/ui/lyric_layout.c — see header. Pure C, host-tested.
#include "ui/lyric_layout.h"
#include <string.h>

// Build the chord string for chords whose column is in [c0, c1), shifted so the
// segment starts at column 0. If carry_idx >= 0, that chord (the one still
// sounding at the start of a wrapped continuation line) is drawn at column 0 so
// the player sees the held chord above the wrapped words. Returns 1 (and writes
// `out`) if anything was drawn.
static int chord_seg_str(const Row *r, int c0, int c1, int carry_idx, char *out, int outsz) {
    int width = c1 - c0;
    if (width > outsz - 1) width = outsz - 1;
    for (int i = 0; i < width; i++) out[i] = ' ';
    out[width] = '\0';
    int maxend = 0, any = 0;
    if (carry_idx >= 0) {
        const char *tx = r->chords[carry_idx].text;
        int len = (int)strlen(tx);
        for (int k = 0; k < len && k < width; k++) out[k] = tx[k];
        if (len > maxend) maxend = len;
        any = 1;
    }
    for (int i = 0; i < r->nchords; i++) {
        int c = r->chords[i].col;
        if (c < c0 || c >= c1) continue;
        int rc = c - c0;
        const char *tx = r->chords[i].text;
        int len = (int)strlen(tx);
        for (int k = 0; k < len && rc + k < width; k++) out[rc + k] = tx[k];
        if (rc + len > maxend) maxend = rc + len;
        any = 1;
    }
    if (!any) return 0;
    if (maxend > width) maxend = width;
    out[maxend] = '\0';
    return 1;
}

// The chord still sounding at column `col` (greatest col strictly less than it),
// or -1 if none / if a chord already starts exactly there.
static int carry_chord_for(const Row *r, int col) {
    for (int i = 0; i < r->nchords; i++) if (r->chords[i].col == col) return -1;
    int best = -1;
    for (int i = 0; i < r->nchords; i++)
        if (r->chords[i].col < col && (best < 0 || r->chords[i].col > r->chords[best].col)) best = i;
    return best;
}

static void push(DispLine *out, int maxout, int *k, DispKind kind, const char *txt) {
    if (*k >= maxout) return;
    out[*k].kind = kind;
    if (txt) { strncpy(out[*k].text, txt, sizeof(out[*k].text) - 1); out[*k].text[sizeof(out[*k].text) - 1] = '\0'; }
    else out[*k].text[0] = '\0';
    (*k)++;
}

int lyric_layout_row(const Row *r, int maxcols, DispLine *out, int maxout) {
    int k = 0;
    if (maxcols < 4) maxcols = 4;

    if (r->kind == ROW_BLANK) { push(out, maxout, &k, DL_BLANK, NULL); return k; }
    if (r->kind != ROW_CHORD_LYRIC) return k;

    char buf[160];

    // Instrumental (no lyric): wrap the chord extent into maxcols-wide chunks.
    if (r->lyric[0] == '\0') {
        int extent = 0;
        for (int i = 0; i < r->nchords; i++) {
            int e = r->chords[i].col + (int)strlen(r->chords[i].text);
            if (e > extent) extent = e;
        }
        for (int c = 0; c < extent && k < maxout; c += maxcols) {
            int e = c + maxcols; if (e > extent) e = extent;
            if (chord_seg_str(r, c, e, -1, buf, sizeof(buf))) push(out, maxout, &k, DL_CHORD, buf);
        }
        return k;
    }

    // Lyric row: word-wrap, slicing the chord row at the same boundaries and
    // carrying the active chord onto each continuation line.
    const char *L = r->lyric;
    int n = (int)strlen(L);
    int i = 0;
    while (i < n && k < maxout) {
        int end;
        if (n - i <= maxcols) {
            end = n;
        } else {
            end = i + maxcols;
            int br = -1;
            for (int x = end; x > i; x--) if (L[x] == ' ') { br = x; break; }
            if (br > i) end = br;          // break at the last space in the window
        }
        int carry = (i > 0) ? carry_chord_for(r, i) : -1;
        if (chord_seg_str(r, i, end, carry, buf, sizeof(buf))) push(out, maxout, &k, DL_CHORD, buf);
        char seg[160];
        int len = end - i;
        if (len > (int)sizeof(seg) - 1) len = (int)sizeof(seg) - 1;
        memcpy(seg, L + i, len);
        seg[len] = '\0';
        push(out, maxout, &k, DL_LYRIC, seg);
        i = (end < n && L[end] == ' ') ? end + 1 : end;   // consume the break space
    }
    return k;
}
