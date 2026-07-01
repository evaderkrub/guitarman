// tests/host/setlist_test.c — pure setlist state machine unit tests.
#include "catalog/setlist.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    Setlist s;
    setlist_init_single(&s);
    assert(!setlist_active(&s));
    assert(setlist_current(&s) == -1);

    int ids[3] = { 5, 2, 9 };
    setlist_init(&s, ids, 3, 5, false);
    assert(setlist_active(&s));
    assert(setlist_current(&s) == 5);
    assert(!setlist_at_end(&s));
    assert(setlist_next(&s) && setlist_current(&s) == 2);
    assert(setlist_next(&s) && setlist_current(&s) == 9);
    assert(setlist_at_end(&s));
    assert(!setlist_next(&s));                 // clamp at end
    assert(setlist_prev(&s) && setlist_current(&s) == 2);
    assert(setlist_prev(&s) && setlist_current(&s) == 5);
    assert(!setlist_prev(&s));                 // clamp at start

    int cd = -1;
    assert(setlist_end_action(&s, &cd) == SETLIST_END_COUNTDOWN && cd == 5);

    setlist_init(&s, ids, 3, 0, false);
    assert(setlist_end_action(&s, &cd) == SETLIST_END_ADVANCE_NOW);

    setlist_init(&s, ids, 3, 4, true);
    assert(setlist_end_action(&s, &cd) == SETLIST_END_HOLD);

    // single-entry set: already at end
    int one[1] = { 7 };
    setlist_init(&s, one, 1, 3, false);
    assert(setlist_at_end(&s) && !setlist_next(&s));

    printf("setlist_test OK\n");
    return 0;
}
