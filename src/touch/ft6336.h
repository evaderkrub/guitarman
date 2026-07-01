#ifndef FT6336_H
#define FT6336_H
#include <stdint.h>
#include <stdbool.h>

// Pure decode of the FT6336U touch-data registers 0x02..0x06:
//   regs[0]=TD_STATUS, regs[1]=P1_XH, regs[2]=P1_XL, regs[3]=P1_YH, regs[4]=P1_YL.
// Returns true and fills raw controller coords when 1..2 touches are present.
bool ft6336_decode(const uint8_t regs[5], uint16_t *x, uint16_t *y);

// Probe the controller on I2C1 (logs chip id over RTT). Returns false on NAK.
bool ft6336_init(void);

// Poll one touch point, mapped to panel (480x320) coordinates. *pressed=false when
// no finger is down. Returns false only on an I2C error.
bool ft6336_read(uint16_t *x, uint16_t *y, bool *pressed);
#endif
