// Passive Atari/C64 joystick: five contacts to GND, no controller power.
#include "circle_joystick.h"
#include "joystick.h"
#include "fb_draw.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
#include "compat/pico/stdlib.h"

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

static void draw_joystick_test(uint8_t state) {
    static const char *labels[] = {
        "UP     DE9 1   GPIO6", "DOWN   DE9 2   GPIO7",
        "LEFT   DE9 3   GPIO8", "RIGHT  DE9 4   GPIO9",
        "FIRE   DE9 6   GPIO16"
    };
    fb_draw_begin();
    vga_clear(C_BG);
    fb_draw_text(24, 24, "JOYSTICK TEST", C_TEXT, C_BG, 2, 0);
    fb_draw_text(24, 52, "Atari/C64 | one fire button", C_DIM, C_BG, 1, 0);
    for (unsigned i = 0; i < 5; ++i) {
        const bool pressed = (state & (1u << i)) != 0;
        const int y = 88 + (int)i * 24;
        fb_draw_text(24, y, labels[i], C_TEXT, C_BG, 1, 0);
        fb_draw_text(240, y, pressed ? "PRESS" : "---",
                     pressed ? C_ACCENT : C_DIM, C_BG, 1, 0);
    }
    fb_draw_text(24, 224, "Any key = start picoM8", C_TEXT, C_BG, 1, 0);
}

static bool keyboard_key_held(void) {
    uint8_t modifiers, keys[6];
    usb_keyboard_input_get_report(&modifiers, keys);
    if (modifiers) return true;
    for (unsigned i = 0; i < sizeof keys; ++i)
        if (keys[i] >= 4) return true; // Ignore empty/error HID usages 0..3.
    return false;
}

void raspim8_joystick_test(void) {
    vga_menu_view(1); // Full, unfiltered menu view on either video output.
    uint8_t previous = 0xffu;
    bool ready = false, acknowledged = false;
    for (;;) {
        usb_keyboard_host_task();
        const uint8_t state = joystick_read();
        if (state != previous) {
            draw_joystick_test(state);
            previous = state;
        }
        const bool held = keyboard_key_held();
        if (!held) {
            if (acknowledged) break;
            ready = true;
        } else if (ready) {
            acknowledged = true;
        }
        // Ignore keys already held on entry; consume the new key's release
        // so it cannot skip the logo or act on the machine selector.
        sleep_ms(acknowledged ? 1 : 10);
    }
    usb_keyboard_input_clear_report();
    vga_menu_view(0);
}
