# GuitarMan — Song & Playlist File Guide

Songs and playlists are plain **text files** you can edit in any text editor
(Notepad, VS Code, etc.). This guide covers how to write them.

## Where files go

GuitarMan reads songs from two places and shows them together in one list:

- **Built-in songs** — three songs are baked into the device and always appear,
  even with no thumb drive. These are read-only.
- **USB thumb drive** — put your own songs and playlists on a **FAT32**-formatted
  drive, in these folders **at the root of the drive**:

```
<drive root>/
├─ songs/
│  ├─ my_song.txt
│  └─ another_song.txt
└─ playlists/
   └─ my_setlist.txt
```

Insert the drive at any time — the song list refreshes automatically. Remove it
and the list falls back to just the built-in songs.

---

# Song files (`songs/*.txt`)

A song file has an optional **header**, then one or more **sections** of chords
and lyrics.

```
title: Red River Valley
artist: Traditional
key: E
capo: 2
scroll: 14

[Verse 1]
E                    Esus4  E
I once was lost but now am found
...
```

## Header

Put these `key: value` lines at the **top of the file, before the first
`[Section]`**. All are optional, and any line you don't recognize is ignored.

| Key | Meaning | Notes |
|-----|---------|-------|
| `title` | Song title shown in the list and top bar | Falls back to the filename if omitted |
| `artist` | Artist, shown after the title in the list | |
| `key` | Musical key, shown in the top bar | Free text, e.g. `E`, `Am`, `G#` |
| `capo` | Capo fret, shown in the top bar | Whole number 1–23; omit or `0` = no capo |
| `scroll` | Starting scroll speed in pixels/second | Whole number; default is `16` |

Key names are not case-sensitive (`Title:` works too).

## Sections

The body is organized into **sections** introduced by a name in square brackets:
`[Intro]`, `[Verse 1]`, `[Chorus]`, `[Bridge]`, etc. Section names show up as
amber headers on screen. A name can be up to 19 characters.

### Reusing a section (type the chorus once)

- A `[Name]` followed by **content** *defines* that section.
- A `[Name]` on its own with **no content** under it (immediately followed by the
  next `[Section]` or the end of the file) *replays* the most recent definition
  of that name.
- To play something several times in a row, list it several times.

```
[Chorus]
G                 C          G
Amazing grace, how sweet the sound

[Verse 2]
... (new lyrics) ...

[Chorus]              <- empty: replays the chorus defined above
[Chorus]              <- list it again to play it twice
```

If you reference a name that was never defined, it's simply skipped.

## Chords: two styles (pick one per song)

GuitarMan auto-detects which style a song uses. **Use one style per file — don't
mix them.**

### Style 1 — Positional (chords on the line above)

Put a line of chords directly **above** the lyric line. Because the on-screen
font is monospace, each chord lands over the character it sits above. Line them
up with spaces.

```
[Verse 1]
C                        G7
Oh I'll twine with my mingles and waving black hair
C                              G7            C
With the roses so red and the lilies so fair
```

- The chord line must be **directly above** its lyric line, with **no blank line
  between them**.
- A chord line with **no lyric under it** (blank line, another chord line, a
  section header, or end of file below it) is treated as an **instrumental** line
  — the chords show with no lyrics. Great for intros:

```
[Intro]
D  Dsus4  D  Dsus4
```

### Style 2 — ChordPro (chords inline in brackets)

Write the chord in `[square brackets]` right before the syllable it changes on.

```
[Verse 1]
Are you [Am]going to [G]Scarborough [Am]Fair?
[C]Parsley, [Am]sage, rose[C]mary and [Am]thyme
```

- A line that is only bracketed chords with no words is an **instrumental** line:
  `[G] [D] [Em] [C]`

> **How detection works:** if *any* line in the file contains a `[` that isn't a
> section header, the whole song is read as ChordPro. So in a Positional song,
> don't put stray `[` characters in the lyrics.

## What counts as a chord

A chord is a note **A–G**, an optional `#` or `b`, then optional qualities and an
optional `/bass` note. Valid examples:

```
G   Am   Em   D7   Dsus4   F#   Bb   C/G   Gmaj7   A7sus4   Cadd9   Bbm   G#m7
```

This matters for **Positional** songs: a chord line is only treated as chords if
**every** token on it is a valid chord. Things like `N.C.`, `x2`, or `(riff)` are
**not** chords, so a line containing them is treated as lyrics. Put such notes on
their own or leave them out.

## Tips & limits

- Save as plain `.txt` (UTF-8 or ASCII). Windows or Unix line endings are fine.
- Keep lyric lines to a reasonable width; long lines word-wrap on screen and the
  chords wrap with them.
- Practical caps per song (extra content is safely truncated, never crashes):
  up to ~256 lines, 16 distinct sections, 32 rows per section, and 10 chords per
  line.

## Saving a new scroll speed (USB songs only)

While a song plays you can change the scroll speed with the **−/+** buttons. For
songs on the **thumb drive**, when you leave the song the new speed is written
back into that file's `scroll:` header automatically (you'll see a brief
"Saved N px/s" message). Built-in songs can't be changed this way (they're
read-only).

---

# Playlist files (`playlists/*.txt`)

A playlist is a **setlist**: an ordered list of songs that plays through
hands-free, auto-advancing from one song to the next.

```
# Friday night set
name: Friday Gig
dwell: 5

amazing_grace.txt      # a song from /songs
red_river_valley               # a built-in song, referenced by name
scarborough_fair
```

## Header (optional, at the top)

| Key | Meaning | Values |
|-----|---------|--------|
| `name` | Display name in the list | Any text; if omitted, the filename is used |
| `dwell` | Seconds to wait between songs | A number (e.g. `5`); `0` = advance immediately; `hold` = wait for you to tap **Next**; if omitted, defaults to `4` |

## Songs

After the header, list **one song per line**:

- Use the song's filename. The `.txt` is optional (`red_river_valley` and `red_river_valley.txt`
  both work).
- Each entry is looked up on the **thumb drive's `/songs` first**, then among the
  **built-in songs** by name — so a setlist can freely mix drive songs and
  built-in ones.
- Lines starting with `#` are comments; blank lines are ignored. You can also add
  a `#` comment after an entry.
- Entries that don't match any song are skipped.
- Up to 48 songs per playlist.

## How it plays

Open a playlist from the list and it starts on the first song. When a song
scrolls to the end:

- **`dwell: 0`** — jumps straight to the next song.
- **`dwell: 5`** (any number) — shows "Next: <song> in 5…" and counts down, then
  advances. Tap the screen during the countdown to **hold** it.
- **`dwell: hold`** — shows the next song and waits until you tap **Next**.

While performing a playlist the transport bar gains **Prev** (`|◁`) and **Next**
(`▷|`) buttons to move through the set by hand. After the last song, you return to
the song list.

---

## Quick reference

**Song file:**
```
title: <text>          # optional header (also: artist, key, capo, scroll)
scroll: 14

[Section Name]         # define a section
<chords + lyrics>
[Section Name]         # empty = replay the section above
```

**Playlist file:**
```
name: <text>           # optional
dwell: 5               # optional: 0=immediate, hold=wait, number=seconds
<song filename>        # one per line; /songs first, then built-in
```

See ready-to-use examples in [`samples/usb-drive/`](../samples/usb-drive/).
