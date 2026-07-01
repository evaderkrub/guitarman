// Host unit test for song_peek_meta.
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "songfmt/song_parse.h"

int main(void) {
    char t[48], a[48];

    song_peek_meta("title: Amazing Grace\nartist: Trad.\n\n[V]\nx\n", t, 48, a, 48);
    assert(!strcmp(t, "Amazing Grace") && !strcmp(a, "Trad."));

    song_peek_meta("[V]\nx\n", t, 48, a, 48);              // no header
    assert(t[0] == '\0' && a[0] == '\0');

    song_peek_meta("title: Only Title\n", t, 48, a, 48);   // header only
    assert(!strcmp(t, "Only Title") && a[0] == '\0');

    song_peek_meta("key: G\nartist: Traditional\ntitle: Red River Valley\n[Intro]\n", t, 48, a, 48);
    assert(!strcmp(t, "Red River Valley") && !strcmp(a, "Traditional"));

    printf("song_meta_test: all passed\n");
    return 0;
}
