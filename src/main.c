// src/main.c — GuitarMan M2a: touch selector + scrolling perform screen.
#include "pico/stdlib.h"
#include "platform/board.h"
#include "platform/diag.h"
#include "platform/ioexp_pcal6524.h"
#include "display/st7796.h"
#include "touch/ft6336.h"
#include "lvgl_port/lvgl_port.h"
#include "ui/ui_nav.h"
#include "ui/ui_perform.h"
#include "storage/song_store.h"
#include "lvgl.h"

int main(void) {
    board_init();
    DIAG("\n=== GuitarMan M3 boot ===\n");

    if (!ioexp_init()) DIAG("ioexp: init FAILED\n");   // I2C1 up + release screen/touch reset

    st7796_init();
    st7796_fill_screen(0x0000);
    lvgl_port_init();

    ft6336_init();
    lvgl_port_register_touch();

    song_store_boot();              // hub power + USB host + mount + first catalog scan (ROM fallback)
    ui_nav_create();                // show the song selector (from the catalog)

    lv_timer_handler();             // render first frame
    board_backlight_set(1);         // backlight on AFTER first frame

    while (true) {
        ui_perform_tick();          // inert unless the perform screen is active
        ui_nav_poll_storage();      // service USB host + refresh selector on hot-plug
        lv_timer_handler();
        sleep_ms(5);
    }
}
