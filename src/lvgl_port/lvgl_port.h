#ifndef LVGL_PORT_H
#define LVGL_PORT_H
// Initialize LVGL + register the ST7796 display (DMA flush) and the tick source.
void lvgl_port_init(void);

// Register the FT6336U as an LVGL pointer device. Call after lvgl_port_init()
// and ft6336_init().
void lvgl_port_register_touch(void);
#endif
