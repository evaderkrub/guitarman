// src/touch/ft6336.c — FT6336U capacitive touch over I2C1 (polled; INT unused).
// Coordinate mapping mirrors the proven freewili reference (usbcamfw src/input/ft6336.c
// / rmpLib rpCAPTouchFT6336): chip-Y -> screen X, chip-X -> screen Y inverted. Reset
// shares the panel HW reset (released via the IO expander before this runs).
#include "touch/ft6336.h"
#ifdef PICO_BUILD
#include "platform/board.h"
#include "platform/diag.h"
#include "hardware/i2c.h"
#define FT6336_I2C  i2c1
#endif

#define FT6336_ADDR        0x38
#define REG_DEVICE_MODE    0x00   // 0 = normal operating mode
#define REG_TD_STATUS      0x02   // low nibble = number of touch points
#define REG_CHIP_ID        0xA3

#define SCREEN_W 480
#define SCREEN_H 320

bool ft6336_decode(const uint8_t regs[5], uint16_t *x, uint16_t *y) {
    // Require exactly one touch point (matches the reference driver).
    if ((regs[0] & 0x0F) != 1) return false;
    // Raw chip coords (mapped to the panel by the caller via map_to_panel).
    *x = (uint16_t)((regs[1] & 0x0F) << 8) | regs[2];   // chip X (P1_X)
    *y = (uint16_t)((regs[3] & 0x0F) << 8) | regs[4];   // chip Y (P1_Y)
    return true;
}

#ifdef PICO_BUILD
// Map chip (raw) coords to the 480x320 panel, mirroring the proven reference:
// screen X = chip Y; screen Y = (SCREEN_H-1) - chip X. Clamped to the panel.
static void map_to_panel(uint16_t chip_x, uint16_t chip_y, uint16_t *x, uint16_t *y) {
    int sx = (int)chip_y;
    int sy = (SCREEN_H - 1) - (int)chip_x;
    if (sx < 0) sx = 0; else if (sx >= SCREEN_W) sx = SCREEN_W - 1;
    if (sy < 0) sy = 0; else if (sy >= SCREEN_H) sy = SCREEN_H - 1;
    *x = (uint16_t)sx;
    *y = (uint16_t)sy;
}

static bool ft_wr(uint8_t reg, uint8_t val) {
    uint8_t b[2] = { reg, val };
    return i2c_write_blocking(FT6336_I2C, FT6336_ADDR, b, 2, false) == 2;
}

bool ft6336_init(void) {
    uint8_t reg = REG_CHIP_ID, id = 0;
    bool ok = (i2c_write_blocking(FT6336_I2C, FT6336_ADDR, &reg, 1, true) == 1)
           && (i2c_read_blocking(FT6336_I2C, FT6336_ADDR, &id, 1, false) == 1);
    ft_wr(REG_DEVICE_MODE, 0x00);   // normal mode (reference writes this before reads)
    DIAG("ft6336: init %s id=0x%02x\n", ok ? "ok" : "NO-ACK", id);
    return ok;
}

bool ft6336_read(uint16_t *x, uint16_t *y, bool *pressed) {
    uint8_t reg = REG_TD_STATUS, raw[5];
    *pressed = false;
    if (i2c_write_blocking(FT6336_I2C, FT6336_ADDR, &reg, 1, true) != 1) return false;
    if (i2c_read_blocking(FT6336_I2C, FT6336_ADDR, raw, 5, false) != 5) return false;
    uint16_t cx = 0, cy = 0;
    if (ft6336_decode(raw, &cx, &cy)) {
        map_to_panel(cx, cy, x, y);
        *pressed = true;
    }
    return true;
}
#endif // PICO_BUILD
