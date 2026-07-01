// src/ui/ui_menu.h — song selector screen.
#ifndef UI_MENU_H
#define UI_MENU_H
#include "lvgl.h"

// Build the selector screen (a touch list of ROM songs). Each row's click opens
// that song via ui_nav_open_song(). Returns the screen object (not yet loaded).
lv_obj_t *ui_menu_create(void);

#endif
