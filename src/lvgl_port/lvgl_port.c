// src/lvgl_port/lvgl_port.c — binds LVGL v9 to the ST7796 panel + FT6336 touch.
#include "lvgl_port/lvgl_port.h"
#include "fw2.h"
#include "pico/stdlib.h"
#include "lvgl.h"

#define DISP_HOR  ST7796_W
#define DISP_VER  ST7796_H
#define BUF_LINES 40                 // 1/8 screen partial buffer
#define BUF_PX    (DISP_HOR * BUF_LINES)

static lv_color_t s_buf1[BUF_PX];
static lv_color_t s_buf2[BUF_PX];

static uint32_t tick_get_cb(void) {
    return to_ms_since_boot(get_absolute_time());
}

static lv_display_t *s_pending_display;

static void flush_done(void) {
    lv_display_flush_ready(s_pending_display);
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;
    // Panel wants big-endian RGB565; LVGL renders little-endian. Swap in place.
    lv_draw_sw_rgb565_swap(px_map, (uint32_t)w * h);
    s_pending_display = disp;
    st7796_flush_async(area->x1, area->y1, area->x2, area->y2,
                       (const uint16_t *)px_map, flush_done);
}

void lvgl_port_init(void) {
    lv_init();
    lv_tick_set_cb(tick_get_cb);

    lv_display_t *disp = lv_display_create(DISP_HOR, DISP_VER);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_display_set_buffers(disp, s_buf1, s_buf2, sizeof(s_buf1),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
}

static void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    uint16_t x = 0, y = 0;
    if (ft6336_poll(&x, &y)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

void lvgl_port_register_touch(void) {
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);
}
