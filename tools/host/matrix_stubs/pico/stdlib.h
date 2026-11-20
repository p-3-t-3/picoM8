#ifndef PICOM8_MATRIX_TEST_STDLIB_H
#define PICOM8_MATRIX_TEST_STDLIB_H
#include <stdbool.h>
#include <stdint.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
uint32_t time_us_32(void);
absolute_time_t get_absolute_time(void);
uint32_t to_ms_since_boot(absolute_time_t value);
void busy_wait_us_32(uint32_t delay);
#endif
