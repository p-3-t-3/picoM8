// =====================================================================
// retro_keyboard.c — libretro vstupy -> HID boot report pro stroje.
// Implementuje platform/usb_keyboard_input.h, které na desce plní USB
// host na Core 1.
// =====================================================================
#include "retro_keyboard.h"
#include "usb_keyboard_input.h"
#include "hid_keys.h"

#include <string.h>

static uint8_t report_mods;
static uint8_t report_keys[6];

typedef struct {
    uint16_t retrok;
    uint8_t usage;
} key_map_t;

// Fyzické klávesy PC -> HID usage. Scroll Lock schválně chybí: na desce
// je to klávesa menu picoM8, v RetroArchu přepíná „Game Focus“ a stroj
// ji nemá nikdy vidět.
static const key_map_t key_map[] = {
    { RETROK_a, 0x04 }, { RETROK_b, 0x05 }, { RETROK_c, 0x06 },
    { RETROK_d, 0x07 }, { RETROK_e, 0x08 }, { RETROK_f, 0x09 },
    { RETROK_g, 0x0A }, { RETROK_h, 0x0B }, { RETROK_i, 0x0C },
    { RETROK_j, 0x0D }, { RETROK_k, 0x0E }, { RETROK_l, 0x0F },
    { RETROK_m, 0x10 }, { RETROK_n, 0x11 }, { RETROK_o, 0x12 },
    { RETROK_p, 0x13 }, { RETROK_q, 0x14 }, { RETROK_r, 0x15 },
    { RETROK_s, 0x16 }, { RETROK_t, 0x17 }, { RETROK_u, 0x18 },
    { RETROK_v, 0x19 }, { RETROK_w, 0x1A }, { RETROK_x, 0x1B },
    { RETROK_y, 0x1C }, { RETROK_z, 0x1D },

    { RETROK_1, 0x1E }, { RETROK_2, 0x1F }, { RETROK_3, 0x20 },
    { RETROK_4, 0x21 }, { RETROK_5, 0x22 }, { RETROK_6, 0x23 },
    { RETROK_7, 0x24 }, { RETROK_8, 0x25 }, { RETROK_9, 0x26 },
    { RETROK_0, 0x27 },

    { RETROK_RETURN, 0x28 }, { RETROK_ESCAPE, 0x29 },
    { RETROK_BACKSPACE, 0x2A }, { RETROK_TAB, 0x2B },
    { RETROK_SPACE, 0x2C }, { RETROK_MINUS, 0x2D },
    { RETROK_EQUALS, 0x2E }, { RETROK_LEFTBRACKET, 0x2F },
    { RETROK_RIGHTBRACKET, 0x30 }, { RETROK_BACKSLASH, 0x31 },
    { RETROK_SEMICOLON, 0x33 }, { RETROK_QUOTE, 0x34 },
    { RETROK_BACKQUOTE, 0x35 }, { RETROK_COMMA, 0x36 },
    { RETROK_PERIOD, 0x37 }, { RETROK_SLASH, 0x38 },
    { RETROK_CAPSLOCK, 0x39 },

    { RETROK_F1, 0x3A }, { RETROK_F2, 0x3B }, { RETROK_F3, 0x3C },
    { RETROK_F4, 0x3D }, { RETROK_F5, 0x3E }, { RETROK_F6, 0x3F },
    { RETROK_F7, 0x40 }, { RETROK_F8, 0x41 }, { RETROK_F9, 0x42 },
    { RETROK_F10, 0x43 }, { RETROK_F11, 0x44 }, { RETROK_F12, 0x45 },

    { RETROK_INSERT, 0x49 }, { RETROK_HOME, 0x4A },
    { RETROK_PAGEUP, 0x4B }, { RETROK_DELETE, 0x4C },
    { RETROK_END, 0x4D }, { RETROK_PAGEDOWN, 0x4E },
    { RETROK_RIGHT, 0x4F }, { RETROK_LEFT, 0x50 },
    { RETROK_DOWN, 0x51 }, { RETROK_UP, 0x52 },

    { RETROK_KP_DIVIDE, 0x54 }, { RETROK_KP_MULTIPLY, 0x55 },
    { RETROK_KP_MINUS, 0x56 }, { RETROK_KP_PLUS, 0x57 },
    { RETROK_KP_ENTER, 0x58 },
    { RETROK_KP1, 0x59 }, { RETROK_KP2, 0x5A }, { RETROK_KP3, 0x5B },
    { RETROK_KP4, 0x5C }, { RETROK_KP5, 0x5D }, { RETROK_KP6, 0x5E },
    { RETROK_KP7, 0x5F }, { RETROK_KP8, 0x60 }, { RETROK_KP9, 0x61 },
    { RETROK_KP0, 0x62 }, { RETROK_KP_PERIOD, 0x63 },
};

static const struct { uint16_t retrok; uint8_t mod; } mod_map[] = {
    { RETROK_LCTRL,  HID_MOD_LCTRL  }, { RETROK_LSHIFT, HID_MOD_LSHIFT },
    { RETROK_LALT,   HID_MOD_LALT   }, { RETROK_RCTRL,  HID_MOD_RCTRL  },
    { RETROK_RSHIFT, HID_MOD_RSHIFT }, { RETROK_RALT,   HID_MOD_RALT   },
};

void retro_kbd_begin(void) {
    report_mods = 0;
    memset(report_keys, 0, sizeof report_keys);
}

void retro_kbd_add_usage(uint8_t usage) {
    if (!usage || picom8_hotkey_usage(usage)) return;
    for (unsigned i = 0; i < sizeof report_keys; ++i) {
        if (report_keys[i] == usage) return;          // už je stisknutá
        if (!report_keys[i]) { report_keys[i] = usage; return; }
    }
    // Plný report: jako skutečná boot klávesnice prostě další klávesu
    // nevidíme. Gamepad se přidává první, takže má přednost.
}

void retro_kbd_add_modifiers(uint8_t mods) { report_mods |= mods; }

void retro_kbd_poll_keyboard(retro_input_state_t input_state) {
    if (!input_state) return;
    for (unsigned i = 0; i < sizeof mod_map / sizeof mod_map[0]; ++i)
        if (input_state(0, RETRO_DEVICE_KEYBOARD, 0, mod_map[i].retrok))
            report_mods |= mod_map[i].mod;
    for (unsigned i = 0; i < sizeof key_map / sizeof key_map[0]; ++i)
        if (input_state(0, RETRO_DEVICE_KEYBOARD, 0, key_map[i].retrok))
            retro_kbd_add_usage(key_map[i].usage);
}

// ---------------------------------------------------------------------
// platform/usb_keyboard_input.h
// ---------------------------------------------------------------------
void usb_keyboard_input_init(void) { retro_kbd_begin(); }

void usb_keyboard_input_set_report(uint8_t modifiers, const uint8_t keycodes[6]) {
    report_mods = modifiers;
    memcpy(report_keys, keycodes, sizeof report_keys);
}

void usb_keyboard_input_clear_report(void) { retro_kbd_begin(); }

void usb_keyboard_input_get_report(uint8_t *modifiers, uint8_t keycodes[6]) {
    *modifiers = report_mods;
    memcpy(keycodes, report_keys, sizeof report_keys);
}

void usb_keyboard_input_get_machine_report(uint8_t *modifiers,
                                           uint8_t keycodes[6]) {
    usb_keyboard_input_get_report(modifiers, keycodes);
}

int usb_keyboard_input_hotkey_held(uint8_t usage) {
    (void)usage;
    return 0;                       // menu otevírá Select, ne klávesa
}

int usb_keyboard_input_usage_held(uint8_t usage) {
    for (unsigned i = 0; i < sizeof report_keys; ++i)
        if (report_keys[i] == usage) return 1;
    return 0;
}

int usb_keyboard_input_key_count(void) {
    int n = 0;
    for (unsigned i = 0; i < sizeof report_keys; ++i) n += report_keys[i] != 0;
    return n;
}
