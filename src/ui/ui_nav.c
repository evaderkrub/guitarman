// src/ui/ui_nav.c — navigation controller. Owns the merged catalog (ROM + USB),
// the current setlist, and the currently-open song. Screen transitions use
// lv_screen_load_anim(..., auto_del=true) so the outgoing screen frees after the
// animation (never deleted mid-event).
#include "ui/ui_nav.h"
#include "ui/ui_menu.h"
#include "ui/ui_perform.h"
#include "catalog/song_catalog.h"
#include "catalog/setlist.h"
#include "catalog/playlist.h"
#include "storage/song_store.h"
#include "songfmt/song_parse.h"
#include "platform/diag.h"
#include "lvgl.h"
#include <string.h>
#include <stdio.h>

static Song    s_song;                 // the currently open song (shared parse target)
static char    s_song_text[12 * 1024]; // USB song read buffer (ROM songs parse from flash)
static Setlist s_set;                  // current playlist play order (inactive => standalone)

static bool s_cur_is_usb = false;      // is the open song a writable USB file?
static char s_cur_name[CATALOG_NAME_MAX] = "";  // its bare filename (for scroll-save)
static bool s_on_menu = true;          // which screen is showing (for hot-plug refresh)

// ---- toast (brief top-layer message) --------------------------------------
static void toast_del_cb(lv_timer_t *t) {
    lv_obj_t *lbl = (lv_obj_t *)lv_timer_get_user_data(t);
    if (lbl) lv_obj_delete(lbl);
    lv_timer_delete(t);
}
static void toast(const char *msg) {
    lv_obj_t *lbl = lv_label_create(lv_layer_top());
    lv_label_set_text(lbl, msg);
    lv_obj_set_style_bg_color(lbl, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(lbl, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xF0F0F0), LV_PART_MAIN);
    lv_obj_set_style_pad_all(lbl, 8, LV_PART_MAIN);
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, 40);
    lv_timer_t *t = lv_timer_create(toast_del_cb, 1500, lbl);
    lv_timer_set_repeat_count(t, 1);
}

// ---- scroll-rate save on leaving a USB song -------------------------------
static void maybe_save_speed(void) {
    if (!s_cur_is_usb || !ui_perform_speed_dirty()) return;
    int px = ui_perform_current_speed();
    if (song_store_save_scroll(s_cur_name, px)) {
        char b[32]; snprintf(b, sizeof b, "Saved %d px/s", px);
        toast(b);
    } else {
        toast("Save failed - drive removed");
    }
}

// ---- open a catalog song (does NOT touch the setlist) ---------------------
static void open_catalog_song(int catalog_idx) {
    const CatalogEntry *e = catalog_song(catalog_idx);
    if (!e) { ui_nav_show_menu(); return; }

    const char *text = NULL;
    if (e->src == SRC_ROM) {
        text = e->rom_text;
        s_cur_is_usb = false;
        s_cur_name[0] = 0;
    } else {
        if (song_store_read_song(e->name, s_song_text, sizeof s_song_text)) {
            text = s_song_text;
            s_cur_is_usb = true;
            snprintf(s_cur_name, sizeof s_cur_name, "%s", e->name);
        } else {
            DIAG("open: USB read failed for %s\n", e->name);
            toast("Read failed");
            ui_nav_show_menu();
            return;
        }
    }
    song_parse(text, &s_song);
    DIAG("open song: %s ok=%d ndefs=%d narr=%d usb=%d\n",
         e->name, (int)s_song.ok, (int)s_song.ndefs, (int)s_song.narr, (int)s_cur_is_usb);
    s_on_menu = false;
    ui_perform_create(&s_song);
}

// ---- public API -----------------------------------------------------------
void ui_nav_show_menu(void) {
    maybe_save_speed();
    s_cur_is_usb = false;
    s_cur_name[0] = 0;
    setlist_init_single(&s_set);
    s_on_menu = true;
    lv_screen_load_anim(ui_menu_create(), LV_SCR_LOAD_ANIM_FADE_IN, 150, 0, true);
}

void ui_nav_create(void) {
    setlist_init_single(&s_set);
    ui_nav_show_menu();
}

void ui_nav_open_song(int catalog_idx) {
    maybe_save_speed();
    setlist_init_single(&s_set);        // standalone song
    open_catalog_song(catalog_idx);
}

void ui_nav_open_playlist(int playlist_idx) {
    maybe_save_speed();
    const CatalogPlaylist *pl = catalog_playlist(playlist_idx);
    if (!pl) { ui_nav_show_menu(); return; }

    static char plbuf[4096];
    Playlist p;
    if (!song_store_read_playlist(pl->file, plbuf, sizeof plbuf)) {
        DIAG("playlist read failed: %s\n", pl->file);
        toast("Playlist read failed");
        return;
    }
    playlist_parse(plbuf, &p);

    int ids[SETLIST_MAX]; int n = 0;
    for (int i = 0; i < p.n && n < SETLIST_MAX; i++) {
        int idx = catalog_find_song(p.entries[i]);
        if (idx >= 0) ids[n++] = idx;
        else DIAG("playlist: unresolved entry '%s' (skipped)\n", p.entries[i]);
    }
    if (n == 0) { toast("Playlist has no songs"); return; }

    setlist_init(&s_set, ids, n, p.dwell_s, p.dwell_hold);
    DIAG("playlist '%s': %d/%d songs, dwell=%s%d\n",
         pl->name, n, p.n, p.dwell_hold ? "hold" : "", p.dwell_hold ? 0 : p.dwell_s);
    open_catalog_song(setlist_current(&s_set));
}

void ui_nav_setlist_next(void) {
    maybe_save_speed();
    if (setlist_next(&s_set)) open_catalog_song(setlist_current(&s_set));
    else ui_nav_show_menu();             // past the last song -> back to selector
}

void ui_nav_setlist_prev(void) {
    maybe_save_speed();
    if (setlist_prev(&s_set)) open_catalog_song(setlist_current(&s_set));
}

bool ui_nav_setlist_active(void) { return setlist_active(&s_set); }

// Title of the next setlist entry (for the "Next: X" prompt); "" if none.
static const char *next_title(void) {
    if (!setlist_active(&s_set) || setlist_at_end(&s_set)) return "";
    // Peek without advancing: the next catalog index is idx[pos+1].
    Setlist tmp = s_set;
    if (!setlist_next(&tmp)) return "";
    const CatalogEntry *e = catalog_song(setlist_current(&tmp));
    return e ? e->title : "";
}

void ui_nav_on_song_end(void) {
    if (!setlist_active(&s_set)) return;        // standalone song: just stop
    if (setlist_at_end(&s_set)) {               // last song of the set: hold on the end
        ui_perform_show_next_prompt("", 0);
        return;
    }
    int cd = 0;
    SetlistEndAction act = setlist_end_action(&s_set, &cd);
    switch (act) {
        case SETLIST_END_ADVANCE_NOW: ui_nav_setlist_next(); break;
        case SETLIST_END_COUNTDOWN:   ui_perform_show_next_prompt(next_title(), cd); break;
        case SETLIST_END_HOLD:        ui_perform_show_next_prompt(next_title(), 0);  break;
    }
}

void ui_nav_poll_storage(void) {
    if (song_store_poll() && s_on_menu) {
        // Catalog changed while on the selector -> repaint it.
        lv_screen_load_anim(ui_menu_create(), LV_SCR_LOAD_ANIM_FADE_IN, 100, 0, true);
    }
}
