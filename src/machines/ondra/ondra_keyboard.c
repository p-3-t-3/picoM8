// Překlad HID reportu do klávesnicové matice Ondry.
//
// Matice je 10 řádků po 5 sloupcích a je aktivní v nule. Mapuje se podle
// fyzické pozice klávesy, ne podle znaku — rozložení Ondry se s PC
// klávesnicí nepotkává a hráč hledá klávesy tam, kde je zvyklý.
#include "ondra.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"

#include <string.h>

static uint8_t rows[10];

static void press(unsigned row, unsigned bit) {
    if (row < 10 && bit < 8) rows[row] &= (uint8_t)~(1u << bit);
}

static void press_usage(uint8_t usage) {
    switch (usage) {
        // Písmena: fyzické pozice USB HID -> matice Ondry.
        case 0x14: press(0,4); break; // Q
        case 0x17: press(0,3); break; // T
        case 0x1A: press(0,2); break; // W
        case 0x08: press(0,1); break; // E
        case 0x15: press(0,0); break; // R

        case 0x04: press(1,4); break; // A
        case 0x0A: press(1,3); break; // G
        case 0x16: press(1,2); break; // S
        case 0x07: press(1,1); break; // D
        case 0x09: press(1,0); break; // F

        case 0x19: press(2,3); break; // V
        case 0x1D: press(2,2); break; // Z
        case 0x1B: press(2,1); break; // X
        case 0x06: press(2,0); break; // C

        case 0x2C: press(3,0); break; // Space
        case 0x39: press(4,2); break; // Caps Lock = ČS

        case 0x28: press(5,4); break; // Enter
        case 0x0B: press(5,3); break; // H
        case 0x0F: press(5,2); break; // L
        case 0x0E: press(5,1); break; // K
        case 0x0D: press(5,0); break; // J

        case 0x13: press(6,4); break; // P
        case 0x1C: press(6,3); break; // Y
        case 0x12: press(6,2); break; // O
        case 0x0C: press(6,1); break; // I
        case 0x18: press(6,0); break; // U

        case 0x05: press(7,3); break; // B
        case 0x52: press(7,2); break; // Up
        case 0x10: press(7,1); break; // M
        case 0x11: press(7,0); break; // N

        case 0x4F: press(8,4); break; // Right
        case 0x51: press(8,2); break; // Down
        case 0x50: press(8,1); break; // Left
        case 0x2A: press(8,1); break; // Backspace = Left

        case 0x62: press(9,4); break; // Numpad 0 = fire
        case 0x5A: press(9,3); break; // Numpad 2
        case 0x60: press(9,2); break; // Numpad 8
        case 0x5C: press(9,1); break; // Numpad 4
        case 0x5E: press(9,0); break; // Numpad 6
        default: break;
    }
}

void ondra_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    memset(rows, 0xFF, sizeof rows);
    if (modifiers & HID_MOD_LSHIFT) press(4,4); // SHIFT
    if (modifiers & HID_MOD_RSHIFT) press(4,1); // NUMBERS
    if (modifiers & HID_MOD_LALT)   press(2,4); // SYMBOLS
    if (modifiers & HID_MOD_RALT)   press(4,2); // ČS
    if (modifiers & HID_MOD_CTRL)   press(7,4); // CTRL

    for (unsigned i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i]) press_usage(keycodes[i]);

    ondra_set_key_matrix(rows);
}
