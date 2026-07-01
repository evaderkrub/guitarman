#include <assert.h>
#include <stdio.h>
#include "touch/ft6336.h"

int main(void) {
    uint16_t x, y;

    // One touch at x=0x123, y=0x0A5.
    uint8_t down[5] = { 0x01, 0x01, 0x23, 0x00, 0xA5 };
    assert(ft6336_decode(down, &x, &y) == true);
    assert(x == 0x123);
    assert(y == 0x0A5);

    // Event-flag bits in the high nibble must be masked off (top 4 bits ignored).
    uint8_t flagged[5] = { 0x01, 0xC1, 0x23, 0x40, 0xA5 };
    assert(ft6336_decode(flagged, &x, &y) == true);
    assert(x == 0x123);
    assert(y == 0x0A5);

    // No touch -> false.
    uint8_t up[5] = { 0x00, 0, 0, 0, 0 };
    assert(ft6336_decode(up, &x, &y) == false);

    // Two touch points -> false (the pointer device requires exactly one).
    uint8_t two[5] = { 0x02, 0x01, 0x23, 0x00, 0xA5 };
    assert(ft6336_decode(two, &x, &y) == false);

    printf("ft6336_decode_test: PASS\n");
    return 0;
}
