// mz800_keyboard.c — MZ-700/800 keyboard matrix from the USB HID report.
// The 8255 PA0-3 select one of ten LS145 columns, PB7..PB0 read its rows
// (active low). Keys map by position like the webulator (mz700-keyboard.js
// and app.js hostKeys): no ASCII translation.
#include "mz800.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"

#include <string.h>

#define KEY(column, bit) (uint8_t)(0x80u | ((column) << 3) | (bit))

// Column / PB bit per HID usage. 0 = not mapped.
static const uint8_t usage_map[0x68] = {
    // letters
    [0x04] = KEY(4, 7), [0x05] = KEY(4, 6), [0x06] = KEY(4, 5), [0x07] = KEY(4, 4), // A B C D
    [0x08] = KEY(4, 3), [0x09] = KEY(4, 2), [0x0a] = KEY(4, 1), [0x0b] = KEY(4, 0), // E F G H
    [0x0c] = KEY(3, 7), [0x0d] = KEY(3, 6), [0x0e] = KEY(3, 5), [0x0f] = KEY(3, 4), // I J K L
    [0x10] = KEY(3, 3), [0x11] = KEY(3, 2), [0x12] = KEY(3, 1), [0x13] = KEY(3, 0), // M N O P
    [0x14] = KEY(2, 7), [0x15] = KEY(2, 6), [0x16] = KEY(2, 5), [0x17] = KEY(2, 4), // Q R S T
    [0x18] = KEY(2, 3), [0x19] = KEY(2, 2), [0x1a] = KEY(2, 1), [0x1b] = KEY(2, 0), // U V W X
    [0x1c] = KEY(1, 7), [0x1d] = KEY(1, 6),                                         // Y Z
    // digits 1-8, 9, 0
    [0x1e] = KEY(5, 7), [0x1f] = KEY(5, 6), [0x20] = KEY(5, 5), [0x21] = KEY(5, 4),
    [0x22] = KEY(5, 3), [0x23] = KEY(5, 2), [0x24] = KEY(5, 1), [0x25] = KEY(5, 0),
    [0x26] = KEY(6, 2), [0x27] = KEY(6, 3),
    [HID_ENTER] = KEY(0, 0), [HID_KP_ENTER] = KEY(0, 0),
    [HID_ESC] = KEY(0, 6),              // GRAPH
    [0x2a] = KEY(8, 7),                 // Backspace = BREAK
    [0x2b] = KEY(0, 4),                 // Tab = ALPHA
    [0x2c] = KEY(6, 4),                 // SPACE
    [0x2d] = KEY(6, 5),                 // - MINUS
    [0x2e] = KEY(6, 6),                 // = CARET
    [0x2f] = KEY(1, 4),                 // [
    [0x30] = KEY(1, 3),                 // ]
    [0x31] = KEY(6, 7),                 // backslash
    [0x32] = KEY(6, 7),                 // non-US # = backslash
    [0x33] = KEY(0, 2),                 // ;
    [0x34] = KEY(0, 1),                 // ' = COLON
    [0x35] = KEY(1, 5),                 // ` = @
    [0x36] = KEY(6, 1),                 // ,
    [0x37] = KEY(6, 0),                 // .
    [0x38] = KEY(7, 0),                 // /
    [0x3a] = KEY(9, 7), [0x3b] = KEY(9, 6), [0x3c] = KEY(9, 5),   // F1-F3
    [0x3d] = KEY(9, 4), [0x3e] = KEY(9, 3),                       // F4-F5
    [HID_F6] = KEY(0, 4),               // ALPHA
    [HID_F7] = KEY(0, 6),               // GRAPH
    [HID_F8] = KEY(8, 7),               // BREAK
    [0x49] = KEY(7, 7),                 // Insert = INST
    [0x4b] = KEY(0, 7),                 // Page Up = underscore / arrow key
    [0x4c] = KEY(7, 6),                 // Delete = DEL
    [0x4d] = KEY(7, 1),                 // End = ?
    [0x4e] = KEY(0, 5),                 // Page Down = pound
    [HID_RIGHT] = KEY(7, 3), [HID_LEFT] = KEY(7, 2),
    [HID_DOWN] = KEY(7, 4), [HID_UP] = KEY(7, 5),
};

static uint8_t columns[MZ800_KEY_COLUMNS];     // pressed bits, active high

static void press(uint8_t key) {
    if (key & 0x80u) columns[(key >> 3) & 15u] |= (uint8_t)(1u << (key & 7u));
}

void mz800_keyboard_reset(void) {
    memset(columns, 0, sizeof columns);
}

void mz800_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    memset(columns, 0, sizeof columns);
    if (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) press(KEY(8, 0));
    if (modifiers & HID_MOD_CTRL) press(KEY(8, 6));
    for (unsigned i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i] < sizeof usage_map) press(usage_map[keycodes[i]]);
}

uint8_t mz800_keyboard_column(uint8_t column) {
    return column < MZ800_KEY_COLUMNS ? (uint8_t)~columns[column] : 0xffu;
}
