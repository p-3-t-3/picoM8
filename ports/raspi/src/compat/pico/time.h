// pico/time.h for Circle.
//
// The only repeating timer in picoM8 is the 31.25 kHz sample generator in
// devices/sn76489.c. On the Pi there is no timer IRQ behind it: the PWM
// sound device (src/circle_audio.cpp) calls the registered callback once
// per output sample from its DMA refill, so the generator is paced by the
// audio clock itself and never drifts against it.
#ifndef RASPIM8_COMPAT_PICO_TIME_H
#define RASPIM8_COMPAT_PICO_TIME_H

#include "stdlib.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t absolute_time_t;

static inline absolute_time_t get_absolute_time(void) { return time_us_64(); }
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000u); }

typedef struct repeating_timer repeating_timer_t;
typedef bool (*repeating_timer_callback_t)(repeating_timer_t *rt);

struct repeating_timer {
    int64_t delay_us;
    repeating_timer_callback_t callback;
    void *user_data;
};

bool add_repeating_timer_us(int64_t delay_us,
                            repeating_timer_callback_t callback,
                            void *user_data, repeating_timer_t *out);

#ifdef __cplusplus
}
#endif

#endif
