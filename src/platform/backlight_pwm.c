// src/platform/backlight_pwm.c — PWM backlight on GPIO25 + ambient-light auto-brightness.
#include "platform/backlight_pwm.h"
#include "hardware/pwm.h"
#include "hardware/gpio.h"

#define BL_PIN 25   // PIN_LCD_BL (board.h)
static uint s_slice;
static bool s_auto;
static float s_smooth = 100.0f;

void backlight_pwm_init(void) {
    gpio_set_function(BL_PIN, GPIO_FUNC_PWM);
    s_slice = pwm_gpio_to_slice_num(BL_PIN);
    pwm_set_wrap(s_slice, 1000);
    pwm_set_enabled(s_slice, true);
    backlight_pwm_set(100);
}

void backlight_pwm_set(uint8_t pct) {
    if (pct > 100) pct = 100;
    pwm_set_gpio_level(BL_PIN, (uint16_t)(pct * 10));   // wrap=1000 -> pct*10
}

void backlight_auto_enable(bool on) {
    s_auto = on;
    if (!on) backlight_pwm_set(100);
}

#define BL_AUTO_MIN_PCT  40.0f    // never dim below this — stays readable in low light
#define BL_AUTO_FULL_LUX 400.0f   // lux at which we reach 100%

void backlight_auto_apply(float lux) {
    if (!s_auto) return;
    // Map lux (0..BL_AUTO_FULL_LUX) -> BL_AUTO_MIN_PCT..100% duty; smooth to avoid flicker.
    float target = BL_AUTO_MIN_PCT + (lux / BL_AUTO_FULL_LUX) * (100.0f - BL_AUTO_MIN_PCT);
    if (target > 100.0f) target = 100.0f; else if (target < BL_AUTO_MIN_PCT) target = BL_AUTO_MIN_PCT;
    s_smooth += (target - s_smooth) * 0.25f;
    backlight_pwm_set((uint8_t)s_smooth);
}
