#ifndef RASPIM8_CIRCLE_JOYSTICK_H
#define RASPIM8_CIRCLE_JOYSTICK_H

// Call once before starting emulation or the joystick diagnostic.
void raspim8_joystick_init(void);

// Show live contacts until a fresh keyboard press and release, before the logo.
void raspim8_joystick_test(void);

#endif
