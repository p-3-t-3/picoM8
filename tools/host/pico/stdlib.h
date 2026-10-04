// Náhrada pico/stdlib.h pro hostitelský běh: menu z ní potřebuje jen
// tight_loop_contents().
#ifndef HOST_PICO_STDLIB_H
#define HOST_PICO_STDLIB_H
static inline void tight_loop_contents(void) {}
#endif
