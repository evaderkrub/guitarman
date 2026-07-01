// src/songfmt/song_parse.c — parse editable song text into the canonical Song.
// Pure C, no hardware deps. See song_model.h / the design spec for the format.
#include "songfmt/song_parse.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

// ---- line storage (split once per parse) ----
#define MAXLINES 256
#define LINEW    128
static char g_lines[MAXLINES][LINEW];
static int  g_nlines;

static void split_lines(const char *t) {
    g_nlines = 0;
    int col = 0;
    for (const char *p = t; ; p++) {
        if (*p == '\n' || *p == '\0') {
            if (g_nlines < MAXLINES) {
                // strip a trailing '\r'
                if (col > 0 && g_lines[g_nlines][col - 1] == '\r') col--;
                g_lines[g_nlines][col] = '\0';
                g_nlines++;
            }
            col = 0;
            if (*p == '\0') break;
        } else {
            if (col < LINEW - 1) g_lines[g_nlines][col++] = *p;
        }
    }
}

static int is_blank(const char *s) {
    for (; *s; s++) if (!isspace((unsigned char)*s)) return 0;
    return 1;
}

// ---- chord grammar ----
int song_is_chord_token(const char *t) {
    if (!t || !*t) return 0;
    const char *p = t;
    if (*p < 'A' || *p > 'G') return 0;
    p++;
    if (*p == '#' || *p == 'b') p++;
    static const char *suf[] = {
        "maj","min","sus","add","dim","aug","M","m","11","13","7","9","2","4","5","6",0
    };
    while (*p) {
        if (*p == '/') {                      // slash bass note
            p++;
            if (*p < 'A' || *p > 'G') return 0;
            p++;
            if (*p == '#' || *p == 'b') p++;
            continue;
        }
        int matched = 0;
        for (int i = 0; suf[i]; i++) {
            size_t n = strlen(suf[i]);
            if (strncmp(p, suf[i], n) == 0) { p += n; matched = 1; break; }
        }
        if (!matched) return 0;
    }
    return 1;
}

// ---- section-header detection ----
// A whole-line "[...]" is a section header, UNLESS the inside is itself a valid
// chord token (so a ChordPro instrumental line like "[G]" is not mistaken for a
// section). Writes the (truncated) name into `name` when true.
static int is_section_header(const char *line, char *name) {
    // trim
    while (*line && isspace((unsigned char)*line)) line++;
    size_t len = strlen(line);
    while (len > 0 && isspace((unsigned char)line[len - 1])) len--;
    if (len < 2 || line[0] != '[' || line[len - 1] != ']') return 0;
    size_t n = len - 2;
    if (n >= SONG_MAX_NAME) n = SONG_MAX_NAME - 1;
    char tmp[SONG_MAX_NAME];
    memcpy(tmp, line + 1, n);
    tmp[n] = '\0';
    if (song_is_chord_token(tmp)) return 0;   // "[G]" etc. is a chord, not a header
    if (name) strcpy(name, tmp);
    return 1;
}

// ---- positional tokenizer: chord tokens + their start columns ----
typedef struct { char text[SONG_MAX_CHORD_LEN]; uint16_t col; } Tok;
static int tokenize(const char *line, Tok *out, int maxout) {
    int n = 0;
    int i = 0;
    while (line[i]) {
        if (isspace((unsigned char)line[i])) { i++; continue; }
        int start = i;
        char buf[64]; int b = 0;
        while (line[i] && !isspace((unsigned char)line[i])) {
            if (b < (int)sizeof(buf) - 1) buf[b++] = line[i];
            i++;
        }
        buf[b] = '\0';
        if (n < maxout) {
            int m = b; if (m > SONG_MAX_CHORD_LEN - 1) m = SONG_MAX_CHORD_LEN - 1;
            memcpy(out[n].text, buf, m);
            out[n].text[m] = '\0';
            out[n].col = (uint16_t)start;
            n++;
        }
    }
    return n;
}

static int is_chord_only_line(const char *line) {
    Tok t[SONG_MAX_ROW_CHORDS];
    int n = tokenize(line, t, SONG_MAX_ROW_CHORDS);
    if (n == 0) return 0;
    // re-tokenize fully to also reject lines with > cap tokens that aren't chords
    int i = 0, count = 0;
    while (line[i]) {
        if (isspace((unsigned char)line[i])) { i++; continue; }
        char buf[64]; int b = 0;
        while (line[i] && !isspace((unsigned char)line[i])) {
            if (b < (int)sizeof(buf) - 1) buf[b++] = line[i];
            i++;
        }
        buf[b] = '\0';
        if (!song_is_chord_token(buf)) return 0;
        count++;
    }
    return count > 0;
}

// ---- row builders ----
static void row_from_chord_tokens(Row *r, const char *chord_line, const char *lyric) {
    memset(r, 0, sizeof(*r));
    r->kind = ROW_CHORD_LYRIC;
    Tok t[SONG_MAX_ROW_CHORDS];
    int n = tokenize(chord_line, t, SONG_MAX_ROW_CHORDS);
    for (int i = 0; i < n; i++) {
        strcpy(r->chords[i].text, t[i].text);
        r->chords[i].col = t[i].col;
    }
    r->nchords = (uint8_t)n;
    if (lyric) {
        size_t m = strlen(lyric);
        if (m > SONG_MAX_LYRIC - 1) m = SONG_MAX_LYRIC - 1;
        memcpy(r->lyric, lyric, m);
        r->lyric[m] = '\0';
    }
}

static void row_from_chordpro(Row *r, const char *line) {
    memset(r, 0, sizeof(*r));
    r->kind = ROW_CHORD_LYRIC;
    int li = 0;
    const char *p = line;
    while (*p) {
        if (*p == '[') {
            const char *q = strchr(p, ']');
            if (q) {
                if (r->nchords < SONG_MAX_ROW_CHORDS) {
                    int n = (int)(q - (p + 1));
                    if (n > SONG_MAX_CHORD_LEN - 1) n = SONG_MAX_CHORD_LEN - 1;
                    memcpy(r->chords[r->nchords].text, p + 1, n);
                    r->chords[r->nchords].text[n] = '\0';
                    r->chords[r->nchords].col = (uint16_t)li;
                    r->nchords++;
                }
                p = q + 1;
                continue;
            }
        }
        if (li < SONG_MAX_LYRIC - 1) r->lyric[li++] = *p;
        p++;
    }
    r->lyric[li] = '\0';
    if (is_blank(r->lyric)) r->lyric[0] = '\0';   // chords-only / instrumental line
}

// ---- section management ----
static int find_def(Song *s, const char *name) {
    for (int i = 0; i < s->ndefs; i++)
        if (strcmp(s->defs[i].name, name) == 0) return i;
    return -1;
}

static void add_row(Section *sec, const Row *r) {
    if (sec->nrows < SONG_MAX_SEC_ROWS) sec->rows[sec->nrows++] = *r;
}

// Parse body lines [start,end) into sec->rows. `chordpro` selects the style.
static void parse_body(Section *sec, int start, int end, int chordpro) {
    sec->nrows = 0;
    int i = start;
    while (i < end) {
        const char *line = g_lines[i];
        if (is_blank(line)) {
            Row r; memset(&r, 0, sizeof(r)); r.kind = ROW_BLANK;
            add_row(sec, &r);
            i++;
            continue;
        }
        if (chordpro) {
            Row r; row_from_chordpro(&r, line);
            add_row(sec, &r);
            i++;
            continue;
        }
        // positional
        if (is_chord_only_line(line)) {
            const char *next = (i + 1 < end) ? g_lines[i + 1] : 0;
            if (next && !is_blank(next) && !is_chord_only_line(next)) {
                Row r; row_from_chord_tokens(&r, line, next);
                add_row(sec, &r);
                i += 2;
            } else {
                Row r; row_from_chord_tokens(&r, line, 0);  // instrumental
                add_row(sec, &r);
                i += 1;
            }
        } else {
            Row r; row_from_chord_tokens(&r, "", line);     // lyric only, no chords
            add_row(sec, &r);
            i += 1;
        }
    }
}

static int body_has_content(int start, int end) {
    for (int i = start; i < end; i++)
        if (!is_blank(g_lines[i])) return 1;
    return 0;
}

bool song_parse(const char *text, Song *out) {
    memset(out, 0, sizeof(*out));
    out->scroll_default = 16;
    out->ok = true;
    if (!text) { strcpy(out->err, "null text"); out->ok = false; return false; }

    split_lines(text);

    // 1) first section header index
    char name[SONG_MAX_NAME];
    int first_sec = g_nlines;
    for (int i = 0; i < g_nlines; i++) {
        if (is_section_header(g_lines[i], name)) { first_sec = i; break; }
    }

    // 2) header region: key: value lines before the first section
    for (int i = 0; i < first_sec; i++) {
        const char *line = g_lines[i];
        if (is_blank(line)) continue;
        const char *colon = strchr(line, ':');
        if (!colon) continue;
        char key[16]; int k = 0;
        for (const char *p = line; p < colon && k < 15; p++)
            key[k++] = (char)tolower((unsigned char)*p);
        key[k] = '\0';
        const char *val = colon + 1;
        while (*val == ' ' || *val == '\t') val++;
        char vbuf[64]; int v = 0;
        for (const char *p = val; *p && v < 63; p++) vbuf[v++] = *p;
        while (v > 0 && isspace((unsigned char)vbuf[v - 1])) v--;
        vbuf[v] = '\0';
        if      (!strcmp(key, "title"))  { strncpy(out->title,  vbuf, sizeof(out->title) - 1); }
        else if (!strcmp(key, "artist")) { strncpy(out->artist, vbuf, sizeof(out->artist) - 1); }
        else if (!strcmp(key, "key"))    { strncpy(out->key,    vbuf, sizeof(out->key) - 1); }
        else if (!strcmp(key, "capo"))   { int cv = atoi(vbuf); if (cv > 0 && cv < 24) out->capo = (uint8_t)cv; }
        else if (!strcmp(key, "scroll")) { int sv = atoi(vbuf); if (sv > 0) out->scroll_default = (uint16_t)sv; }
    }

    // 3) chordpro detection: any non-(whole-line-bracket) line containing '['
    int chordpro = 0;
    for (int i = 0; i < g_nlines; i++) {
        if (is_section_header(g_lines[i], name)) continue;
        if (strchr(g_lines[i], '[')) { chordpro = 1; break; }
    }

    // 4) walk sections
    int i = first_sec;
    while (i < g_nlines) {
        if (!is_section_header(g_lines[i], name)) { i++; continue; }
        // body spans (i+1 .. next header or EOF)
        int bstart = i + 1;
        int bend = bstart;
        while (bend < g_nlines && !is_section_header(g_lines[bend], (char[SONG_MAX_NAME]){0}))
            bend++;

        if (body_has_content(bstart, bend)) {
            int idx = find_def(out, name);
            if (idx < 0) {
                if (out->ndefs >= SONG_MAX_DEFS) { strcpy(out->err, "too many sections"); out->ok = false; return false; }
                idx = out->ndefs++;
                strncpy(out->defs[idx].name, name, SONG_MAX_NAME - 1);
            }
            parse_body(&out->defs[idx], bstart, bend, chordpro);   // (re)define
            if (out->narr < SONG_MAX_ARR) out->arrangement[out->narr++] = (uint8_t)idx;
        } else {
            int idx = find_def(out, name);
            if (idx >= 0) {
                if (out->narr < SONG_MAX_ARR) out->arrangement[out->narr++] = (uint8_t)idx;
            }
            // else: dangling reference — skip silently (caller may log)
        }
        i = bend;
    }

    return out->ok;
}

void song_peek_meta(const char *text, char *title, int tsz, char *artist, int asz) {
    if (tsz) title[0] = '\0';
    if (asz) artist[0] = '\0';
    if (!text) return;
    const char *p = text;
    char line[128];
    while (*p) {
        int n = 0;
        while (*p && *p != '\n') { if (n < (int)sizeof(line) - 1) line[n++] = *p; p++; }
        if (*p == '\n') p++;
        if (n > 0 && line[n - 1] == '\r') n--;
        line[n] = '\0';
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        // Stop at the first whole-line [section] header — end of the header region.
        if (s[0] == '[') {
            int L = (int)strlen(s);
            while (L > 0 && (s[L - 1] == ' ' || s[L - 1] == '\t' || s[L - 1] == '\r')) L--;
            if (L >= 2 && s[L - 1] == ']') break;
        }
        char *colon = strchr(s, ':');
        if (!colon) continue;
        char key[16]; int k = 0;
        for (char *q = s; q < colon && k < 15; q++) key[k++] = (char)tolower((unsigned char)*q);
        key[k] = '\0';
        char *val = colon + 1;
        while (*val == ' ' || *val == '\t') val++;
        int vl = (int)strlen(val);
        while (vl > 0 && isspace((unsigned char)val[vl - 1])) vl--;
        val[vl] = '\0';
        if (!strcmp(key, "title") && tsz)  { strncpy(title, val, tsz - 1);  title[tsz - 1] = '\0'; }
        else if (!strcmp(key, "artist") && asz) { strncpy(artist, val, asz - 1); artist[asz - 1] = '\0'; }
    }
}

void song_for_each_row(const Song *s, void (*cb)(const Row *, void *), void *ud) {
    for (int a = 0; a < s->narr; a++) {
        const Section *sec = &s->defs[s->arrangement[a]];
        for (int r = 0; r < sec->nrows; r++) cb(&sec->rows[r], ud);
    }
}
