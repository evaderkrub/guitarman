// src/catalog/setlist.h — pure setlist (playlist play-order) state machine.
// Stores already-resolved catalog indices; resolution happens in ui_nav at open
// time. No hardware/LVGL dependencies (host-unit-tested).
#ifndef CATALOG_SETLIST_H
#define CATALOG_SETLIST_H
#include <stdint.h>
#include <stdbool.h>

#define SETLIST_MAX 48

typedef enum {
    SETLIST_END_ADVANCE_NOW,   // dwell 0: advance immediately
    SETLIST_END_COUNTDOWN,     // dwell N: count down N seconds then advance
    SETLIST_END_HOLD           // dwell hold: wait for a manual tap
} SetlistEndAction;

typedef struct {
    int      idx[SETLIST_MAX];   // catalog song indices, in play order
    uint8_t  n;
    uint8_t  pos;                // current position [0, n)
    uint16_t dwell_s;
    bool     dwell_hold;
    bool     active;             // false => standalone song (no playlist)
} Setlist;

void setlist_init_single(Setlist *s);                         // active=false
void setlist_init(Setlist *s, const int *idx, int n, uint16_t dwell_s, bool dwell_hold);
bool setlist_active(const Setlist *s);
int  setlist_current(const Setlist *s);                       // catalog idx, or -1
bool setlist_at_end(const Setlist *s);                        // pos == n-1
bool setlist_next(Setlist *s);                                // advance; false if already at end
bool setlist_prev(Setlist *s);                                // retreat; false if at start
SetlistEndAction setlist_end_action(const Setlist *s, int *countdown_s);  // dwell policy

#endif // CATALOG_SETLIST_H
