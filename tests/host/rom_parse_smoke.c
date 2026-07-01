// Smoke test: every baked ROM song parses into a well-formed Song.
#include <assert.h>
#include <stdio.h>
#include "songfmt/song_parse.h"
#include "songs_rom/song_rom.h"

int main(void) {
    assert(g_rom_song_count >= 1);
    for (int i = 0; i < g_rom_song_count; i++) {
        Song s;
        char t[48], a[48];
        song_peek_meta(g_rom_songs[i].text, t, 48, a, 48);
        assert(song_parse(g_rom_songs[i].text, &s));
        assert(s.ok);
        assert(s.ndefs > 0);
        assert(s.narr > 0);
        printf("rom_parse_smoke: %-18s ok ndefs=%d narr=%d title=\"%s\" artist=\"%s\"\n",
               g_rom_songs[i].name, s.ndefs, s.narr, t, a);
    }
    return 0;
}
