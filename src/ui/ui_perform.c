// src/ui/ui_perform.c — scrolling performance screen with a tap-to-reveal
// transport overlay (List / Play-Pause / speed -/+).
//
// Lyrics are word-wrapped to the screen width; because the font is monospace the
// chord row is sliced at the same character boundaries so chords stay above their
// letters. The song starts paused with the first line at the vertical middle, and
// scrolling stops (no loop) once the last line reaches the middle.
#include "ui/ui_perform.h"
#include "ui/theme.h"
#include "ui/transport.h"
#include "ui/lyric_layout.h"
#include "ui/ui_nav.h"
#include "display/st7796.h"
#include "platform/diag.h"
#include "lvgl.h"
#include <string.h>
#include <stdio.h>

#define SCREEN_W ST7796_W
#define SCREEN_H ST7796_H
#define START_Y  (SCREEN_H / 2)     // first line begins at the vertical middle
#define OVERLAY_MS 3000

static lv_obj_t   *s_scr, *s_col, *s_overlay, *s_play_lbl, *s_speed_lbl;
static lv_obj_t   *s_prev_btn, *s_next_btn, *s_next_lbl;
static lv_timer_t *s_hide_timer;
static lv_timer_t *s_count_timer;   // end-of-song auto-advance countdown
static int         s_count_remaining;
static char        s_next_title[64];
static float       s_offset;
static int         s_pmax;          // max scroll: last line ends near the middle
static int         s_maxcols;       // wrap width in characters
static uint32_t    s_last_tick;
static bool        s_active;
static bool        s_ended;         // end-of-song hook already fired for this song
static int         s_loaded_speed;  // speed the song opened with (for dirty check)
static bool        s_speed_dirty;   // speed changed from loaded default
static int         s_drag_dist;     // |finger travel| during a press, to tell drag from tap

static void cancel_countdown(void) {
    if (s_count_timer) { lv_timer_delete(s_count_timer); s_count_timer = NULL; }
}

static void apply_scroll_y(void) {
    if (s_offset < 0) s_offset = 0;
    if (s_offset > (float)s_pmax) s_offset = (float)s_pmax;
    if (s_col) lv_obj_set_y(s_col, START_Y - (int)s_offset);
}

// ---- labels ----
static lv_obj_t *make_label(lv_obj_t *parent, const char *text, uint32_t color) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, PERFORM_FONT, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv_color_hex(color), LV_PART_MAIN);
    return l;
}

// Render a row as wrapped display lines (chord lines blue, lyric lines white).
// The wrap + chord-slice logic lives in the host-tested lyric_layout module.
static void emit_row(lv_obj_t *col, const Row *r) {
    DispLine dl[32];
    int m = lyric_layout_row(r, s_maxcols, dl, 32);
    for (int j = 0; j < m; j++) {
        if (dl[j].kind == DL_CHORD)      make_label(col, dl[j].text, COL_CHORD);
        else                              make_label(col, dl[j].text[0] ? dl[j].text : " ", COL_LYRIC);
    }
}

// ---- overlay ----
static void update_speed_lbl(void) {
    if (s_speed_lbl) {
        char b[16];
        snprintf(b, sizeof(b), "%d px/s", (int)transport_speed());
        lv_label_set_text(s_speed_lbl, b);
    }
}

static void hide_timer_cb(lv_timer_t *t) {
    if (s_overlay) lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_timer_delete(t);
    s_hide_timer = NULL;
}

static void arm_overlay(void) {
    if (!s_overlay) return;
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_overlay);
    if (s_hide_timer) lv_timer_delete(s_hide_timer);
    s_hide_timer = lv_timer_create(hide_timer_cb, OVERLAY_MS, NULL);
}

static void press_cb(lv_event_t *e) {
    (void)e;
    s_drag_dist = 0;
    if (s_count_timer) {                 // a touch cancels an auto-advance countdown (hold)
        cancel_countdown();
        if (s_next_lbl) {
            char b[80];
            if (s_next_title[0]) snprintf(b, sizeof b, "Next: %s  (tap " LV_SYMBOL_NEXT ")", s_next_title);
            else                 snprintf(b, sizeof b, "End of set");
            lv_label_set_text(s_next_lbl, b);
        }
    }
}

// Drag up/down to scroll the song manually (works whether playing or paused).
static void pressing_cb(lv_event_t *e) {
    (void)e;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t v;
    lv_indev_get_vect(indev, &v);          // movement since last cycle
    s_offset -= (float)v.y;                 // finger up -> scroll forward
    s_drag_dist += (v.y < 0 ? -v.y : v.y);
    apply_scroll_y();
}

// A real tap (no significant drag) reveals the transport overlay.
static void tap_cb(lv_event_t *e) { (void)e; if (s_drag_dist > 8) return; arm_overlay(); }

static void mark_speed_dirty(void) { s_speed_dirty = ((int)transport_speed() != s_loaded_speed); }

static void list_cb(lv_event_t *e)   { (void)e; ui_nav_show_menu(); }
static void prev_cb(lv_event_t *e)   { (void)e; ui_nav_setlist_prev(); }
static void next_cb(lv_event_t *e)   { (void)e; ui_nav_setlist_next(); }
static void play_cb(lv_event_t *e)   {
    (void)e;
    transport_toggle_pause();
    lv_label_set_text(s_play_lbl, transport_is_paused() ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE);
    DIAG("pause=%d\n", (int)transport_is_paused());
    arm_overlay();
}
static void slower_cb(lv_event_t *e) { (void)e; transport_step(-1); mark_speed_dirty(); update_speed_lbl(); DIAG("speed=%d\n",(int)transport_speed()); arm_overlay(); }
static void faster_cb(lv_event_t *e) { (void)e; transport_step(+1); mark_speed_dirty(); update_speed_lbl(); DIAG("speed=%d\n",(int)transport_speed()); arm_overlay(); }

static lv_obj_t *make_btn(lv_obj_t *p, const char *txt, lv_event_cb_t cb, int w, lv_obj_t **out_lbl) {
    lv_obj_t *b = lv_button_create(p);
    lv_obj_set_size(b, w, 64);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x283042), LV_PART_MAIN);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_center(l);
    if (out_lbl) *out_lbl = l;
    return b;
}

static void scr_delete_cb(lv_event_t *e) {
    // Only tear down module state if the screen being deleted is still the active
    // one. On a setlist advance (perform -> perform) the new screen has already
    // installed its objects into these globals before the OLD screen's deferred
    // auto-delete fires (150 ms fade); without this guard the old screen's delete
    // handler would wipe the live new screen's state and freeze it.
    if (lv_event_get_target(e) != s_scr) return;
    s_active = false;
    s_col = s_overlay = s_play_lbl = s_speed_lbl = NULL;
    s_prev_btn = s_next_btn = s_next_lbl = NULL;
    if (s_hide_timer) { lv_timer_delete(s_hide_timer); s_hide_timer = NULL; }
    cancel_countdown();
}

void ui_perform_create(const Song *song) {
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(COL_BG), LV_PART_MAIN);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_scr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_scr, tap_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(s_scr, press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_scr, pressing_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_scr, scr_delete_cb, LV_EVENT_DELETE, NULL);

    // Wrap width from the monospace advance (font-agnostic).
    lv_point_t sz;
    lv_text_get_size(&sz, "MMMMMMMMMM", PERFORM_FONT, 0, 0, LV_COORD_MAX, 0);
    int chw = sz.x / 10; if (chw < 1) chw = 1;
    s_maxcols = (SCREEN_W - 16) / chw;
    if (s_maxcols < 8) s_maxcols = 8;
    if (s_maxcols > 150) s_maxcols = 150;
    DIAG("perform: chw=%d maxcols=%d\n", chw, s_maxcols);

    s_col = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_col);
    lv_obj_remove_flag(s_col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(s_col, SCREEN_W - 12, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(s_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_col, 0, LV_PART_MAIN);
    // s_col is clickable (lv_obj default) and covers the viewport, so taps/drags on
    // the lyrics land here. Labels are non-clickable so they don't intercept.
    lv_obj_add_event_cb(s_col, tap_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(s_col, press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_col, pressing_cb, LV_EVENT_PRESSING, NULL);

    for (int a = 0; a < song->narr; a++) {
        const Section *sec = &song->defs[song->arrangement[a]];
        if (a > 0) make_label(s_col, " ", COL_LYRIC);
        char hdr[SONG_MAX_NAME + 2];
        hdr[0] = '['; strncpy(hdr + 1, sec->name, SONG_MAX_NAME);
        hdr[1 + strlen(sec->name)] = ']'; hdr[2 + strlen(sec->name)] = '\0';
        make_label(s_col, hdr, COL_HEADER);
        for (int r = 0; r < sec->nrows; r++) emit_row(s_col, &sec->rows[r]);
    }

    lv_obj_update_layout(s_scr);
    int content_h = lv_obj_get_height(s_col);
    int line_h = lv_font_get_line_height(PERFORM_FONT);
    s_pmax = content_h - line_h;          // stop with the last line at the middle
    if (s_pmax < 0) s_pmax = 0;
    s_offset = 0;
    lv_obj_set_pos(s_col, 8, START_Y);

    // Fixed top header (title / key / capo). Opaque so the lyrics scroll behind it.
    lv_obj_t *bar = lv_obj_create(s_scr);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, SCREEN_W, 30);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COL_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *hl = lv_label_create(bar);
    char hb[96];
    const char *kk = song->key[0] ? song->key : "-";
    if (song->capo > 0) snprintf(hb, sizeof(hb), "%s    Key %s    Capo %d", song->title, kk, song->capo);
    else                snprintf(hb, sizeof(hb), "%s    Key %s    (no capo)", song->title, kk);
    lv_label_set_text(hl, hb);
    lv_obj_set_style_text_font(hl, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(hl, lv_color_hex(COL_HEADER), LV_PART_MAIN);
    lv_obj_center(hl);

    // Start paused: the song waits at the middle until the user presses play.
    transport_init((float)song->scroll_default);
    transport_set_paused(true);
    s_loaded_speed = (int)song->scroll_default;
    s_speed_dirty = false;
    s_ended = false;
    cancel_countdown();

    // End-of-song "Next: X" banner (hidden until the scroll reaches the end).
    s_next_lbl = lv_label_create(s_scr);
    lv_label_set_text(s_next_lbl, "");
    lv_obj_set_style_text_font(s_next_lbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_next_lbl, lv_color_hex(COL_HEADER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_next_lbl, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_next_lbl, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_next_lbl, 6, LV_PART_MAIN);
    lv_obj_align(s_next_lbl, LV_ALIGN_BOTTOM_MID, 0, -96);
    lv_obj_add_flag(s_next_lbl, LV_OBJ_FLAG_HIDDEN);

    s_overlay = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_overlay);
    lv_obj_set_size(s_overlay, SCREEN_W, 88);
    lv_obj_align(s_overlay, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_flex_flow(s_overlay, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_overlay, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);

    // Overlay: [List] [|< Prev] [>/||] [-] [speed] [+] [Next >|]. Prev/Next are
    // shown only while performing a playlist (hidden objects are skipped by flex).
    make_btn(s_overlay, LV_SYMBOL_LIST, list_cb, 68, NULL);
    s_prev_btn = make_btn(s_overlay, LV_SYMBOL_PREV, prev_cb, 56, NULL);
    make_btn(s_overlay, LV_SYMBOL_PLAY, play_cb, 60, &s_play_lbl);   // starts paused -> show PLAY
    make_btn(s_overlay, LV_SYMBOL_MINUS, slower_cb, 50, NULL);
    s_speed_lbl = make_label(s_overlay, "", COL_LYRIC);
    lv_obj_set_style_text_font(s_speed_lbl, &lv_font_montserrat_16, LV_PART_MAIN);
    make_btn(s_overlay, LV_SYMBOL_PLUS, faster_cb, 50, NULL);
    s_next_btn = make_btn(s_overlay, LV_SYMBOL_NEXT, next_cb, 56, NULL);
    update_speed_lbl();

    if (!ui_nav_setlist_active()) {
        lv_obj_add_flag(s_prev_btn, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_next_btn, LV_OBJ_FLAG_HIDDEN);
    }

    s_last_tick = lv_tick_get();
    s_active = true;
    lv_screen_load_anim(s_scr, LV_SCR_LOAD_ANIM_FADE_IN, 150, 0, true);  // auto-delete old screen
    arm_overlay();   // show the controls initially so Play is discoverable
}

void ui_perform_tick(void) {
    if (!s_active || !s_col) return;
    uint32_t now = lv_tick_get();
    uint32_t dms = now - s_last_tick;
    s_last_tick = now;
    if (dms > 200) dms = 200;

    s_offset += transport_effective_speed() * (float)dms / 1000.0f;
    apply_scroll_y();   // clamps to [0, s_pmax] (stop at the end, no loop) and applies y

    // Fire the end-of-song hook once, when the scroll reaches the end. ui_nav
    // decides what to do (advance the setlist, count down, hold, or just stop).
    if (!s_ended && s_pmax > 0 && s_offset >= (float)s_pmax) {
        s_ended = true;
        ui_nav_on_song_end();
    }
}

bool ui_perform_speed_dirty(void) { return s_speed_dirty; }
int  ui_perform_current_speed(void) { return (int)transport_speed(); }

static void countdown_cb(lv_timer_t *t) {
    if (--s_count_remaining > 0) {
        if (s_next_lbl) {
            char b[80];
            snprintf(b, sizeof b, "Next: %s  in %d", s_next_title[0] ? s_next_title : "-", s_count_remaining);
            lv_label_set_text(s_next_lbl, b);
        }
        return;
    }
    s_count_timer = NULL;      // null the global before deleting (we're in its cb)
    lv_timer_delete(t);
    ui_nav_setlist_next();     // loads the next song's screen (deletes this one)
}

void ui_perform_show_next_prompt(const char *next_title, int countdown_s) {
    if (!s_active) return;
    snprintf(s_next_title, sizeof s_next_title, "%s", next_title ? next_title : "");
    if (s_next_lbl) {
        lv_obj_remove_flag(s_next_lbl, LV_OBJ_FLAG_HIDDEN);
        char b[80];
        if (countdown_s > 0)
            snprintf(b, sizeof b, "Next: %s  in %d", s_next_title[0] ? s_next_title : "-", countdown_s);
        else if (s_next_title[0])
            snprintf(b, sizeof b, "Next: %s  (tap " LV_SYMBOL_NEXT ")", s_next_title);
        else
            snprintf(b, sizeof b, "End of set");
        lv_label_set_text(s_next_lbl, b);
    }
    arm_overlay();
    cancel_countdown();
    if (countdown_s > 0) {
        s_count_remaining = countdown_s;
        s_count_timer = lv_timer_create(countdown_cb, 1000, NULL);
    }
}
