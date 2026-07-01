// src/ui/transport.c — pure scroll transport state. No hardware/LVGL deps.
#include "ui/transport.h"

static float s_speed;
static bool  s_paused;

void transport_init(float default_speed) {
    if (default_speed < TRANSPORT_SPEED_MIN) default_speed = TRANSPORT_SPEED_MIN;
    if (default_speed > TRANSPORT_SPEED_MAX) default_speed = TRANSPORT_SPEED_MAX;
    s_speed = default_speed;
    s_paused = false;
}

void transport_toggle_pause(void) { s_paused = !s_paused; }

void transport_set_paused(bool paused) { s_paused = paused; }

void transport_step(int dir) {
    if (dir > 0) s_speed += TRANSPORT_SPEED_STEP;
    else if (dir < 0) s_speed -= TRANSPORT_SPEED_STEP;
    if (s_speed < TRANSPORT_SPEED_MIN) s_speed = TRANSPORT_SPEED_MIN;
    if (s_speed > TRANSPORT_SPEED_MAX) s_speed = TRANSPORT_SPEED_MAX;
}

float transport_effective_speed(void) { return s_paused ? 0.0f : s_speed; }
float transport_speed(void)           { return s_speed; }
bool  transport_is_paused(void)       { return s_paused; }
