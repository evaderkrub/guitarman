#ifndef BACKLIGHT_PWM_H
#define BACKLIGHT_PWM_H
#include <stdint.h>
#include <stdbool.h>
void backlight_pwm_init(void);            // PWM on GPIO25, starts at 100%
void backlight_pwm_set(uint8_t pct);      // 0..100 duty
void backlight_auto_enable(bool on);      // enable/disable lux-driven brightness
void backlight_auto_apply(float lux);     // if enabled, map lux->duty (smoothed)
#endif
