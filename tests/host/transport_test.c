// Host unit test for the pure transport state machine.
#include <assert.h>
#include <stdio.h>
#include "ui/transport.h"

int main(void) {
    transport_init(18.0f);
    assert(transport_speed() == 18.0f);
    assert(!transport_is_paused());
    assert(transport_effective_speed() == 18.0f);

    transport_toggle_pause();
    assert(transport_is_paused());
    assert(transport_effective_speed() == 0.0f);
    assert(transport_speed() == 18.0f);          // speed preserved while paused
    transport_toggle_pause();
    assert(transport_effective_speed() == 18.0f);

    transport_step(+1); assert(transport_speed() == 20.0f);   // +2
    transport_step(-1); transport_step(-1); assert(transport_speed() == 16.0f);

    for (int i = 0; i < 50; i++) transport_step(-1);
    assert(transport_speed() == 4.0f);           // clamp low
    for (int i = 0; i < 50; i++) transport_step(+1);
    assert(transport_speed() == 60.0f);          // clamp high

    transport_set_paused(true);  assert(transport_is_paused());  assert(transport_effective_speed() == 0.0f);
    transport_set_paused(false); assert(!transport_is_paused()); assert(transport_effective_speed() == 60.0f);

    printf("transport_test: all passed\n");
    return 0;
}
