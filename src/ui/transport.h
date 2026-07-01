// src/ui/transport.h — pure scroll transport state (speed + pause). No LVGL.
#ifndef TRANSPORT_H
#define TRANSPORT_H
#include <stdbool.h>

#define TRANSPORT_SPEED_MIN   4.0f
#define TRANSPORT_SPEED_MAX   60.0f
#define TRANSPORT_SPEED_STEP  2.0f

void  transport_init(float default_speed);   // set speed, clear pause
void  transport_toggle_pause(void);
void  transport_set_paused(bool paused);
void  transport_step(int dir);                // dir>0 faster, dir<0 slower; clamps
float transport_effective_speed(void);        // 0 while paused, else speed
float transport_speed(void);                   // current target speed
bool  transport_is_paused(void);

#endif
