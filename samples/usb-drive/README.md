# Sample USB thumb-drive content (M3)

Copy the **`songs/`** and **`playlists/`** folders from here to the **root** of a
FAT32-formatted USB thumb drive, then insert the drive into the FreeWili 2.

```
<drive root>/
├─ songs/
│  ├─ scarborough_fair.txt   (ChordPro inline style)
│  └─ wildwood_flower.txt    (positional two-line style)
└─ playlists/
   └─ practice.txt           (setlist mixing USB + ROM songs, dwell: 5)
```

What to expect on the device (see the M3 spec §10 verification):

1. **Selector** lists the "Practice Set" playlist first, then the songs: the 3
   baked-in ROM songs **plus** Scarborough Fair and Wildwood Flower from the drive.
2. **Open a USB song** → it parses and scrolls (both chord styles render).
3. **Scroll-save:** change the speed on a USB song, then leave it (List/Next) →
   a "Saved N px/s" toast appears and the file's `scroll:` header is rewritten
   (check the file on a PC). ROM songs have no Save (they're read-only).
4. **Playlist:** open "Practice Set" → it plays song 1, and at end-of-song shows
   "Next: … in 5" and auto-advances; tapping during the countdown holds it;
   Prev/Next step through the set; past the last song returns to the selector.
5. **Hot-plug:** pull the drive mid-song → scrolling continues; the selector
   returns to ROM-only; a pending speed-save toasts "drive removed".

RTT (`tools/rtt.ps1 -Seconds N`) logs `scan: N songs, M playlists`,
`open song: …`, `saved scroll=NN`, and `usb: inserted/removed`.
