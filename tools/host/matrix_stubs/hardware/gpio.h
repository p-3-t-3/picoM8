#ifndef PICOM8_MATRIX_TEST_GPIO_H
#define PICOM8_MATRIX_TEST_GPIO_H
#include "pico/stdlib.h"
#define GPIO_IN 0
#define GPIO_OUT 1
void gpio_init(uint pin);
void gpio_put(uint pin, bool value);
void gpio_set_dir(uint pin, bool output);
void gpio_disable_pulls(uint pin);
void gpio_pull_up(uint pin);
bool gpio_get(uint pin);
#endif
