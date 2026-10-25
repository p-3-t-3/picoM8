#ifndef PICOM8_TEST_CIRCLE_GPIOPIN_H
#define PICOM8_TEST_CIRCLE_GPIOPIN_H

#include <cassert>
#include <cstdint>

enum TGPIOMode { GPIOModeUnknown, GPIOModeInputPullUp };
extern uint32_t test_gpio_levels;
extern TGPIOMode test_gpio_modes[32];
extern unsigned test_gpio_assignments;

class CGPIOPin {
public:
    CGPIOPin() : pin(32) {}
    void AssignPin(unsigned value) {
        assert(pin == 32 && value < 32);
        pin = value;
        ++test_gpio_assignments;
    }
    void SetMode(TGPIOMode mode) {
        assert(pin < 32);
        test_gpio_modes[pin] = mode;
    }
    static uint32_t ReadAll() { return test_gpio_levels; }
private:
    unsigned pin;
};

#endif
