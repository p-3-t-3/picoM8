// hardware/gpio.h for Circle. The audio pin is fixed by the Pi (3.5 mm
// jack, GPIO40/41 driven by the PWM sound device), so pin setup is a no-op.
#ifndef RASPIM8_COMPAT_HW_GPIO_H
#define RASPIM8_COMPAT_HW_GPIO_H

#define GPIO_FUNC_PWM 4

static inline void gpio_set_function(unsigned gpio, unsigned fn) {
    (void)gpio;
    (void)fn;
}

#endif
