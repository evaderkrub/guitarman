// Host unit tests for the song parser. Build: gcc -I src this src/songfmt/song_parse.c
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "songfmt/song_parse.h"

static void test_header(void) {
    Song s;
    const char *t = "title: Red River Valley\nartist: Traditional\nkey: G\nscroll: 18\n\n[Verse 1]\nhello\n";
    assert(song_parse(t, &s));
    assert(s.ok);
    assert(strcmp(s.title, "Red River Valley") == 0);
    assert(strcmp(s.artist, "Traditional") == 0);
    assert(strcmp(s.key, "G") == 0);
    assert(s.scroll_default == 18);
}

static void test_header_defaults(void) {
    Song s;
    assert(song_parse("[V]\nhi\n", &s));
    assert(s.scroll_default == 16);   // default when unset
    assert(s.title[0] == '\0');
}

static void test_chord_token(void) {
    const char *yes[] = {"G","D","A7","Em","Dsus4","F#","Bb","C/G","A7sus4","Cmaj7","G5","Gb",0};
    const char *no[]  = {"like","the","Hello","brown,","(verse)","123","","Bag",0};
    for (int i = 0; yes[i]; i++) { if(!song_is_chord_token(yes[i])) printf("FAIL yes %s\n", yes[i]); assert(song_is_chord_token(yes[i])); }
    for (int i = 0; no[i];  i++) { if(song_is_chord_token(no[i]))  printf("FAIL no %s\n", no[i]);  assert(!song_is_chord_token(no[i])); }
}

static int g_rows;
static void count_cb(const Row *r, void *u) { (void)r; (void)u; g_rows++; }

static void test_reuse(void) {
    Song s;
    const char *t =
        "[Chorus]\nred river valley\n\n[Verse 1]\nfound out\n\n[Chorus]\n\n[Chorus]\n";
    assert(song_parse(t, &s));
    assert(s.ndefs == 2);                       // Chorus, Verse 1 defined once each
    assert(s.narr == 4);                        // Chorus, Verse1, Chorus, Chorus
    assert(s.arrangement[0] == s.arrangement[2]);
    assert(s.arrangement[2] == s.arrangement[3]);
    g_rows = 0; song_for_each_row(&s, count_cb, 0);
    assert(g_rows > 0);
}

static void test_undefined_ref_skipped(void) {
    Song s;
    const char *t = "[Chorus]\n\n[Verse 1]\nhi\n";   // Chorus referenced before defined
    assert(song_parse(t, &s));
    assert(s.ok);
    // Only Verse 1 is a real def; the dangling Chorus reference is skipped.
    assert(s.ndefs == 1);
    assert(s.narr == 1);
}

static const Row *first_lyric_row(const Song *s) {
    const Section *d = &s->defs[s->arrangement[0]];
    for (int i = 0; i < d->nrows; i++)
        if (d->rows[i].kind == ROW_CHORD_LYRIC) return &d->rows[i];
    return 0;
}

static void test_chordpro(void) {
    Song s;
    const char *t = "[V]\nI [G]once was lost but [D]now am found\n";
    assert(song_parse(t, &s));
    const Row *r = first_lyric_row(&s);
    assert(r);
    assert(strcmp(r->lyric, "I once was lost but now am found") == 0);
    assert(r->nchords == 2);
    assert(r->chords[0].col == 2  && strcmp(r->chords[0].text, "G") == 0);
    assert(r->chords[1].col == 20 && strcmp(r->chords[1].text, "D") == 0);
}

static void test_positional(void) {
    Song s;
    const char *t = "[V]\n   G        D\nhello there world\n";
    assert(song_parse(t, &s));
    const Row *r = first_lyric_row(&s);
    assert(r);
    assert(strcmp(r->lyric, "hello there world") == 0);
    assert(r->nchords == 2);
    assert(r->chords[0].col == 3  && strcmp(r->chords[0].text, "G") == 0);
    assert(r->chords[1].col == 12 && strcmp(r->chords[1].text, "D") == 0);
}

static void test_instrumental(void) {
    Song s;
    const char *t = "[Intro]\nD Dsus4 D Dsus4\n";   // chord-only line, no lyric beneath
    assert(song_parse(t, &s));
    const Row *r = first_lyric_row(&s);
    assert(r);
    assert(r->lyric[0] == '\0');
    assert(r->nchords == 4);
    assert(r->chords[0].col == 0 && strcmp(r->chords[0].text, "D") == 0);
    assert(strcmp(r->chords[1].text, "Dsus4") == 0);
}

static void test_empty_no_crash(void) {
    Song s;
    assert(song_parse("", &s));
    assert(s.ok);
    assert(s.narr == 0);
    assert(s.ndefs == 0);
}

int main(void) {
    test_header();
    test_header_defaults();
    test_chord_token();
    test_reuse();
    test_undefined_ref_skipped();
    test_chordpro();
    test_positional();
    test_instrumental();
    test_empty_no_crash();
    printf("song_parse_test: all passed\n");
    return 0;
}
