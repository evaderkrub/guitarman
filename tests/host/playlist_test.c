// tests/host/playlist_test.c — pure playlist parser unit tests.
#include "catalog/playlist.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static Playlist P;

int main(void) {
    // name + dwell + entries, comments, blank lines, .txt stripping
    playlist_parse(
        "# my set\n"
        "name: Friday Gig\n"
        "dwell: 5\n"
        "\n"
        "amazing_grace.txt   # from /songs\n"
        "red_river_valley\n", &P);
    assert(strcmp(P.name, "Friday Gig") == 0);
    assert(P.dwell_hold == false);
    assert(P.dwell_s == 5);
    assert(P.n == 2);
    assert(strcmp(P.entries[0], "amazing_grace") == 0);
    assert(strcmp(P.entries[1], "red_river_valley") == 0);

    // dwell: 0 -> immediate
    playlist_parse("dwell: 0\nx\n", &P);
    assert(P.dwell_hold == false && P.dwell_s == 0 && P.n == 1);

    // dwell: hold (case-insensitive) -> wait for tap
    playlist_parse("dwell: HOLD\nx\n", &P);
    assert(P.dwell_hold == true && P.n == 1);

    // unset dwell -> default, missing name -> ""
    playlist_parse("only_song.txt\n", &P);
    assert(P.name[0] == '\0');
    assert(P.dwell_hold == false && P.dwell_s == PLAYLIST_DWELL_DEFAULT);
    assert(P.n == 1 && strcmp(P.entries[0], "only_song") == 0);

    // headers only honored before the first entry
    playlist_parse("song_a\nname: too late\n", &P);
    assert(P.name[0] == '\0');
    assert(P.n == 2 && strcmp(P.entries[1], "name: too late") == 0);

    // empty input
    playlist_parse("", &P);
    assert(P.n == 0);

    // over-cap truncation
    char big[4096]; int o = 0;
    for (int i = 0; i < PLAYLIST_MAX_ENTRIES + 5; i++) o += sprintf(big + o, "s%d\n", i);
    playlist_parse(big, &P);
    assert(P.n == PLAYLIST_MAX_ENTRIES);
    assert(P.truncated == true);

    printf("playlist_test OK\n");
    return 0;
}
