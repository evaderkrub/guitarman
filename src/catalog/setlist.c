// src/catalog/setlist.c — see setlist.h.
#include "catalog/setlist.h"
#include <string.h>

void setlist_init_single(Setlist *s) {
    memset(s, 0, sizeof *s);
    s->active = false;
}

void setlist_init(Setlist *s, const int *idx, int n, uint16_t dwell_s, bool dwell_hold) {
    memset(s, 0, sizeof *s);
    if (n > SETLIST_MAX) n = SETLIST_MAX;
    for (int i = 0; i < n; i++) s->idx[i] = idx[i];
    s->n = (uint8_t)n;
    s->pos = 0;
    s->dwell_s = dwell_s;
    s->dwell_hold = dwell_hold;
    s->active = (n > 0);
}

bool setlist_active(const Setlist *s) { return s->active; }

int setlist_current(const Setlist *s) {
    return (s->active && s->pos < s->n) ? s->idx[s->pos] : -1;
}

bool setlist_at_end(const Setlist *s) { return s->active && s->pos + 1 >= s->n; }

bool setlist_next(Setlist *s) {
    if (!s->active || s->pos + 1 >= s->n) return false;
    s->pos++;
    return true;
}

bool setlist_prev(Setlist *s) {
    if (!s->active || s->pos == 0) return false;
    s->pos--;
    return true;
}

SetlistEndAction setlist_end_action(const Setlist *s, int *countdown_s) {
    if (s->dwell_hold) return SETLIST_END_HOLD;
    if (s->dwell_s == 0) return SETLIST_END_ADVANCE_NOW;
    if (countdown_s) *countdown_s = s->dwell_s;
    return SETLIST_END_COUNTDOWN;
}
