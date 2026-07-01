# Compile + run host unit tests with the system gcc (pure logic only, no Pico SDK).
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot  # repo root (this script lives in tools/)
$out  = "$env:TEMP/gm_host_tests"
New-Item -ItemType Directory -Force -Path $out | Out-Null

# Song parser: header, chord grammar, section reuse, row column math.
gcc -I "$root/src" "$root/tests/host/song_parse_test.c" "$root/src/songfmt/song_parse.c" -o "$out/song_parse_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile song_parse_test failed" }
& "$out/song_parse_test.exe"; if ($LASTEXITCODE -ne 0) { throw "song_parse_test FAILED" }

# ROM smoke: parse the baked ROM songs and assert they are well-formed.
$romSrcs = (Get-ChildItem "$root/src/songs_rom" -Filter *.c | ForEach-Object { $_.FullName })
gcc -I "$root/src" "$root/tests/host/rom_parse_smoke.c" "$root/src/songfmt/song_parse.c" @romSrcs -o "$out/rom_parse_smoke.exe"
if ($LASTEXITCODE -ne 0) { throw "compile rom_parse_smoke failed" }
& "$out/rom_parse_smoke.exe"; if ($LASTEXITCODE -ne 0) { throw "rom_parse_smoke FAILED" }

# FT6336 touch decode (pure; hardware paths are #ifdef PICO_BUILD).
gcc -I "$root/src" "$root/tests/host/ft6336_decode_test.c" "$root/src/touch/ft6336.c" -o "$out/ft6336_decode_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile ft6336_decode_test failed" }
& "$out/ft6336_decode_test.exe"; if ($LASTEXITCODE -ne 0) { throw "ft6336_decode_test FAILED" }

# Lyric layout: word-wrap keeps chords on the wrapped line.
gcc -I "$root/src" "$root/tests/host/lyric_layout_test.c" "$root/src/ui/lyric_layout.c" -o "$out/lyric_layout_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile lyric_layout_test failed" }
& "$out/lyric_layout_test.exe"; if ($LASTEXITCODE -ne 0) { throw "lyric_layout_test FAILED" }

# Transport: pure speed/pause state machine.
gcc -I "$root/src" "$root/tests/host/transport_test.c" "$root/src/ui/transport.c" -o "$out/transport_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile transport_test failed" }
& "$out/transport_test.exe"; if ($LASTEXITCODE -ne 0) { throw "transport_test FAILED" }

# song_peek_meta: selector label extraction.
gcc -I "$root/src" "$root/tests/host/song_meta_test.c" "$root/src/songfmt/song_parse.c" -o "$out/song_meta_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile song_meta_test failed" }
& "$out/song_meta_test.exe"; if ($LASTEXITCODE -ne 0) { throw "song_meta_test FAILED" }

# M3 playlist parser: headers, dwell modes, comments, .txt strip, over-cap.
gcc -I "$root/src" "$root/tests/host/playlist_test.c" "$root/src/catalog/playlist.c" -o "$out/playlist_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile playlist_test failed" }
& "$out/playlist_test.exe"; if ($LASTEXITCODE -ne 0) { throw "playlist_test FAILED" }

# M3 setlist state machine: next/prev clamp, at_end, dwell end-action.
gcc -I "$root/src" "$root/tests/host/setlist_test.c" "$root/src/catalog/setlist.c" -o "$out/setlist_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile setlist_test failed" }
& "$out/setlist_test.exe"; if ($LASTEXITCODE -ne 0) { throw "setlist_test FAILED" }

# M3 song catalog: merge ROM+USB, ordering, find, over-cap.
gcc -I "$root/src" "$root/tests/host/song_catalog_test.c" "$root/src/catalog/song_catalog.c" "$root/src/songfmt/song_parse.c" -o "$out/song_catalog_test.exe"
if ($LASTEXITCODE -ne 0) { throw "compile song_catalog_test failed" }
& "$out/song_catalog_test.exe"; if ($LASTEXITCODE -ne 0) { throw "song_catalog_test FAILED" }

Write-Host "All host tests passed."
