#include "pmd85.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"

#include <string.h>

static uint8_t columns[16];
static uint8_t shift_stop;

static void key_down(unsigned line, uint8_t mask) {
    if (line < 16) columns[line] |= mask;
}

static void key_usage(uint8_t usage) {
    switch (usage) {
    case 0x2b: key_down(13, 0x01); break; // Tab
    case 0x58: key_down(13, 0x10); break; // Numpad Enter
    case 0x28: key_down(14, 0x10); break; // Enter
    case 0x2c: key_down(0,  0x10); break; // Space
    case 0x4b: key_down(14, 0x01); break; // PageUp
    case 0x4e: key_down(14, 0x02); break; // PageDown
    case 0x4d: key_down(13, 0x08); break; // End
    case 0x4a: key_down(13, 0x04); break; // Home
    case 0x50: key_down(12, 0x04); break; // Left
    case 0x52: key_down(12, 0x08); break; // Up
    case 0x4f: key_down(14, 0x04); break; // Right
    case 0x51: key_down(14, 0x08); break; // Down
    case 0x49: key_down(12, 0x02); break; // Insert
    case 0x4c: key_down(13, 0x02); break; // Delete
    case 0x2a: key_down(12, 0x04); break; // Backspace = left
    case 0x29: shift_stop |= 0x40; break; // Escape = STOP

    case 0x27: key_down(9, 0x02); break; // 0
    case 0x1e: key_down(0, 0x02); break; // 1
    case 0x1f: key_down(1, 0x02); break; // 2
    case 0x20: key_down(2, 0x02); break; // 3
    case 0x21: key_down(3, 0x02); break; // 4
    case 0x22: key_down(4, 0x02); break; // 5
    case 0x23: key_down(5, 0x02); break; // 6
    case 0x24: key_down(6, 0x02); break; // 7
    case 0x25: key_down(7, 0x02); break; // 8
    case 0x26: key_down(8, 0x02); break; // 9

    case 0x04: key_down(0, 0x08); break; // A
    case 0x05: key_down(5, 0x10); break; // B
    case 0x06: key_down(3, 0x10); break; // C
    case 0x07: key_down(2, 0x08); break; // D
    case 0x08: key_down(2, 0x04); break; // E
    case 0x09: key_down(3, 0x08); break; // F
    case 0x0a: key_down(4, 0x08); break; // G
    case 0x0b: key_down(5, 0x08); break; // H
    case 0x0c: key_down(7, 0x04); break; // I
    case 0x0d: key_down(6, 0x08); break; // J
    case 0x0e: key_down(7, 0x08); break; // K
    case 0x0f: key_down(8, 0x08); break; // L
    case 0x10: key_down(7, 0x10); break; // M
    case 0x11: key_down(6, 0x10); break; // N
    case 0x12: key_down(8, 0x04); break; // O
    case 0x13: key_down(9, 0x04); break; // P
    case 0x14: key_down(0, 0x04); break; // Q
    case 0x15: key_down(3, 0x04); break; // R
    case 0x16: key_down(1, 0x08); break; // S
    case 0x17: key_down(4, 0x04); break; // T
    case 0x18: key_down(6, 0x04); break; // U
    case 0x19: key_down(4, 0x10); break; // V
    case 0x1a: key_down(1, 0x04); break; // W
    case 0x1b: key_down(2, 0x10); break; // X
    case 0x1c: key_down(5, 0x04); break; // Y
    case 0x1d: key_down(1, 0x10); break; // Z

    case 0x3a: key_down(0,  0x01); break; // F1
    case 0x3b: key_down(1,  0x01); break; // F2
    case 0x3c: key_down(2,  0x01); break; // F3
    case 0x3d: key_down(3,  0x01); break; // F4
    case 0x3e: key_down(4,  0x01); break; // F5
    case 0x3f: key_down(5,  0x01); break; // F6
    case 0x40: key_down(6,  0x01); break; // F7
    case 0x41: key_down(7,  0x01); break; // F8
    case 0x42: key_down(8,  0x01); break; // F9
    case 0x43: key_down(9,  0x01); break; // F10
    case 0x44: key_down(10, 0x01); break; // F11
    case 0x45: key_down(11, 0x01); break; // F12

    case 0x33: key_down(9,  0x08); break; // Semicolon
    case 0x2e: key_down(11, 0x08); break; // Equal
    case 0x36: key_down(8,  0x10); break; // Comma
    case 0x2d: key_down(10, 0x02); break; // Minus
    case 0x37: key_down(9,  0x10); break; // Period
    case 0x38: key_down(10, 0x10); break; // Slash
    case 0x35: key_down(12, 0x01); break; // Backquote
    case 0x2f: key_down(10, 0x04); break; // BracketLeft
    case 0x31: key_down(11, 0x02); break; // Backslash
    case 0x30: key_down(11, 0x04); break; // BracketRight
    case 0x34: key_down(10, 0x08); break; // Quote
    default: break;
    }
}

void pmd85_keyboard_reset(void) {
    memset(columns, 0, sizeof columns);
    shift_stop = 0;
}

void pmd85_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    pmd85_keyboard_reset();
    if (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) shift_stop |= 0x20;
    // PMD 85 maps the right Ctrl key to its CTRL matrix input.
    if (modifiers & HID_MOD_RCTRL) shift_stop |= 0x40;

    for (unsigned i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i]) key_usage(keycodes[i]);
}

uint8_t pmd85_keyboard_read_b(uint8_t port_a) {
    return (uint8_t)(((~columns[port_a & 0x0fu]) & 0x1fu) |
                     ((~shift_stop) & 0x60u));
}
