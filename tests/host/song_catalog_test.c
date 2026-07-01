// tests/host/song_catalog_test.c — merged catalog unit tests.
// A host stub supplies an empty ROM index so catalog_reset_rom() links; USB
// entries are injected directly (no FatFS).
#include "catalog/song_catalog.h"
#include "songs_rom/song_rom.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

const RomSong g_rom_songs[1] = { { "stub", "" } };
const int g_rom_song_count = 0;

int main(void) {
    catalog_reset_rom();                       // 0 ROM songs on host
    assert(catalog_song_count() == 0);
    assert(catalog_playlist_count() == 0);

    assert(catalog_add_usb_song("red_river_valley", "Red River Valley", "Traditional"));
    assert(catalog_add_usb_song("grace", "Amazing Grace", ""));
    assert(catalog_song_count() == 2);
    assert(catalog_song(0)->src == SRC_USB);
    assert(strcmp(catalog_song(0)->title, "Red River Valley") == 0);
    assert(strcmp(catalog_song(0)->artist, "Traditional") == 0);

    // empty title -> falls back to filename
    assert(catalog_add_usb_song("nohdr", "", ""));
    assert(strcmp(catalog_song(2)->title, "nohdr") == 0);

    assert(catalog_find_song("grace") == 1);
    assert(catalog_find_song("nope") == -1);

    assert(catalog_add_playlist("friday", "Friday Gig"));
    assert(catalog_playlist_count() == 1);
    assert(strcmp(catalog_playlist(0)->name, "Friday Gig") == 0);
    assert(strcmp(catalog_playlist(0)->file, "friday") == 0);

    // playlist with empty display name -> falls back to filename
    assert(catalog_add_playlist("practice", ""));
    assert(strcmp(catalog_playlist(1)->name, "practice") == 0);

    // over-cap songs
    for (int i = 0; i < CATALOG_MAX_SONGS; i++) {
        char nm[8]; sprintf(nm, "z%d", i);
        catalog_add_usb_song(nm, nm, "");
    }
    assert(catalog_song_count() == CATALOG_MAX_SONGS);
    assert(catalog_songs_truncated());

    // reset clears everything
    catalog_reset_rom();
    assert(catalog_song_count() == 0 && catalog_playlist_count() == 0);
    assert(!catalog_songs_truncated());

    printf("song_catalog_test OK\n");
    return 0;
}
