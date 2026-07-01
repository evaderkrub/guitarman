// src/ui/ui_menu.c — song selector: a touch list of playlists then songs, sourced
// from the merged catalog (ROM + USB). Tapping a playlist starts a setlist;
// tapping a song opens it standalone.
#include "ui/ui_menu.h"
#include "ui/ui_nav.h"
#include "ui/theme.h"
#include "catalog/song_catalog.h"
#include <stdint.h>
#include <stdio.h>

static void song_cb(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    ui_nav_open_song(idx);
}
static void playlist_cb(lv_event_t *e) {
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    ui_nav_open_playlist(idx);
}

static void style_button(lv_obj_t *btn, uint32_t text_color) {
    lv_obj_set_style_text_font(btn, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1E1E2E), LV_PART_MAIN);
    lv_obj_set_style_text_color(btn, lv_color_hex(text_color), LV_PART_MAIN);
}

lv_obj_t *ui_menu_create(void) {
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), LV_PART_MAIN);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "GuitarMan");
    lv_obj_set_style_text_color(title, lv_color_hex(COL_HEADER), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);

    lv_obj_t *list = lv_list_create(scr);
    lv_obj_set_size(list, 464, 262);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_style_bg_color(list, lv_color_hex(0x141420), LV_PART_MAIN);
    lv_obj_set_style_border_width(list, 0, LV_PART_MAIN);

    // Playlists first (amber, list glyph), then songs (audio glyph).
    for (int i = 0; i < catalog_playlist_count(); i++) {
        const CatalogPlaylist *p = catalog_playlist(i);
        char label[80];
        snprintf(label, sizeof label, "%s", p->name);
        lv_obj_t *btn = lv_list_add_button(list, LV_SYMBOL_LIST, label);
        style_button(btn, COL_HEADER);
        lv_obj_add_event_cb(btn, playlist_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    for (int i = 0; i < catalog_song_count(); i++) {
        const CatalogEntry *e = catalog_song(i);
        char label[110];
        if (e->artist[0]) snprintf(label, sizeof label, "%s  -  %s", e->title, e->artist);
        else              snprintf(label, sizeof label, "%s", e->title);
        lv_obj_t *btn = lv_list_add_button(list, LV_SYMBOL_AUDIO, label);
        style_button(btn, COL_LYRIC);
        lv_obj_add_event_cb(btn, song_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    return scr;
}
