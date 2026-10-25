#include "../../ports/raspi/src/circle_joystick.h"
#include "joystick.h"
#include <circle/gpiopin.h>
#include <cstdio>

uint32_t test_gpio_levels;
TGPIOMode test_gpio_modes[32];
unsigned test_gpio_assignments;

int main() {
    assert(joystick_read() == 0); // Safe before hardware initialization.
    raspim8_joystick_init();
    raspim8_joystick_init();
    assert(test_gpio_assignments == 5);
    const unsigned pins[] = { 6, 7, 8, 9, 16 };
    uint32_t input_mask = 0;
    for (unsigned pin : pins) input_mask |= 1u << pin;
    for (unsigned pin = 0; pin < 32; ++pin)
        assert(test_gpio_modes[pin] == ((input_mask & (1u << pin))
               ? GPIOModeInputPullUp : GPIOModeUnknown));

    // Exercise every contact combination, including diagonals and fire.
    for (unsigned state = 0; state < 32; ++state) {
        test_gpio_levels = ~uint32_t(0);
        for (unsigned i = 0; i < 5; ++i)
            if (state & (1u << i)) test_gpio_levels &= ~(1u << pins[i]);
        assert(joystick_read() == state);
        // Unrelated low pins (including future fire 2 and the video switch)
        // must not affect the result.
        test_gpio_levels &= input_mask;
        assert(joystick_read() == state);
    }
    std::puts("PASS: joystick GPIO pull-ups, isolation and all 32 contact combinations");
}
