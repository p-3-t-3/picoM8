// Passive Atari/C64 joystick: five contacts to GND, no controller power.
#include "circle_joystick.h"
#include "joystick.h"

#include <circle/gpiopin.h>

static const unsigned gpio_pins[] = { 6, 7, 8, 9, 16 }; // U, D, L, R, Fire
static CGPIOPin inputs[5];
static bool initialized;

void raspim8_joystick_init(void) {
    if (initialized) return;
    for (unsigned i = 0; i < 5; ++i) {
        inputs[i].AssignPin(gpio_pins[i]);
        inputs[i].SetMode(GPIOModeInputPullUp);
    }
    initialized = true;
}

uint8_t joystick_read(void) {
    if (!initialized) return 0;
    const uint32_t pressed = ~CGPIOPin::ReadAll();
    uint8_t state = 0;
    for (unsigned i = 0; i < 5; ++i)
        if (pressed & (1u << gpio_pins[i])) state |= (uint8_t)(1u << i);
    return state;
}
