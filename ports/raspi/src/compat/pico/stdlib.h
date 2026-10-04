// pico/stdlib.h for Circle: only the pieces picoM8's shared code touches.
#ifndef RASPIM8_COMPAT_PICO_STDLIB_H
#define RASPIM8_COMPAT_PICO_STDLIB_H

#include <stdbool.h>
#include <stdint.h>
#include "../pico.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int uint;

static inline void tight_loop_contents(void) {}

// Implemented in src/compat_pico.cpp on top of the 1 MHz system timer.
uint64_t time_us_64(void);
void sleep_us(uint64_t us);
void sleep_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif
