// hardware/pwm.h for Circle.
//
// devices/sn76489.c drives one RP2040 PWM slice with 8-bit levels
// (wrap 255). Here the level just lands in a variable that the PWM sound
// device samples right after each generator callback (src/circle_audio.cpp).
#ifndef RASPIM8_COMPAT_HW_PWM_H
#define RASPIM8_COMPAT_HW_PWM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int unused; } pwm_config;

void raspim8_audio_set_level(uint16_t level);   // 0..255, 128 = silence

static inline unsigned pwm_gpio_to_slice_num(unsigned gpio) { (void)gpio; return 0; }
static inline unsigned pwm_gpio_to_channel(unsigned gpio) { (void)gpio; return 0; }
static inline pwm_config pwm_get_default_config(void) { pwm_config c = {0}; return c; }
static inline void pwm_config_set_wrap(pwm_config *c, uint16_t wrap) { (void)c; (void)wrap; }
static inline void pwm_config_set_clkdiv(pwm_config *c, float div) { (void)c; (void)div; }
static inline void pwm_init(unsigned slice, pwm_config *c, bool start) {
    (void)slice; (void)c; (void)start;
}
static inline void pwm_set_chan_level(unsigned slice, unsigned chan, uint16_t level) {
    (void)slice; (void)chan;
    raspim8_audio_set_level(level);
}

#ifdef __cplusplus
}
#endif

#endif
