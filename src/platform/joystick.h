// Physical joystick state, independent of the emulated machine's polarity.
#ifndef PICOM8_JOYSTICK_H
#define PICOM8_JOYSTICK_H

#include <stdint.h>

enum {
    JOYSTICK_UP    = 1u << 0,
    JOYSTICK_DOWN  = 1u << 1,
    JOYSTICK_LEFT  = 1u << 2,
    JOYSTICK_RIGHT = 1u << 3,
    JOYSTICK_FIRE  = 1u << 4,
};

#ifdef __cplusplus
extern "C" {
#endif

// Pressed inputs are set bits; no joystick is zero. Only the Pi HAT has
// physical inputs so far. Other platforms keep their existing controls.
#if defined(RASPIM8) && RASPIM8
uint8_t joystick_read(void);
#else
static inline uint8_t joystick_read(void) { return 0; }
#endif

#ifdef __cplusplus
}
#endif

#endif
