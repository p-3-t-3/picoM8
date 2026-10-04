// Klávesnice MSX1: HID report -> maticové řádky 0-10, aktivní v nule.
// Reads machine input from the shared usb_keyboard_input report.
#include "msx1.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"

#include <string.h>

static uint8_t rows[MSX1_KEY_ROWS];

static void press(uint8_t row, uint8_t bit) {
    if (row < MSX1_KEY_ROWS && bit < 8)
        rows[row] &= (uint8_t)~(1u << bit);
}

static void press_letter(uint8_t usage) {
    // HID A..Z -> řádky 2..5 standardní matice.
    static const uint8_t row[26] = {
        2,2,3,3,3,3,3,3,3,3,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5
    };
    static const uint8_t bit[26] = {
        6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7,0,1,2,3,4,5,6,7
    };
    unsigned i = usage - 0x04u;
    press(row[i], bit[i]);
}

static void press_number(uint8_t usage) {
    if (usage >= 0x1eu && usage <= 0x24u) press(0, (uint8_t)(usage - 0x1du));
    else if (usage == 0x25u) press(1, 0);       // 8
    else if (usage == 0x26u) press(1, 1);       // 9
    else if (usage == 0x27u) press(0, 0);       // 0
}

static void press_function(uint8_t usage) {
    int fn = usage - 0x3a;                      // F1 = 0
    if (fn >= 5 && fn <= 9) {                   // F6..F10 = SHIFT+F1..F5
        press(6, 0);
        fn -= 5;
    }
    if (fn >= 0 && fn <= 2) press(6, (uint8_t)(5 + fn));
    else if (fn == 3) press(7, 0);
    else if (fn == 4) press(7, 1);
}

static void press_usage(uint8_t usage) {
    if (usage >= 0x04u && usage <= 0x1du) { press_letter(usage); return; }
    if (usage >= 0x1eu && usage <= 0x27u) { press_number(usage); return; }
    if (usage >= 0x3au && usage <= 0x43u) { press_function(usage); return; }

    switch (usage) {
    case 0x28: press(7, 7); break;      // Enter
    case 0x29: press(7, 2); break;      // Esc
    case 0x2a: press(7, 5); break;      // Backspace
    case 0x2b: press(7, 3); break;      // Tab
    case 0x2c: press(8, 0); break;      // mezerník
    case 0x2d: press(1, 2); break;      // -
    case 0x2e: press(1, 3); break;      // =
    case 0x2f: press(1, 5); break;      // [
    case 0x30: press(1, 6); break;      // ]
    case 0x31:
    case 0x64: press(1, 4); break;      // zpětné lomítko
    case 0x33: press(1, 7); break;      // ;
    case 0x34: press(2, 0); break;      // '
    case 0x35: press(2, 1); break;      // `
    case 0x36: press(2, 2); break;      // ,
    case 0x37: press(2, 3); break;      // .
    case 0x38: press(2, 4); break;      // /
    case 0x39: press(6, 3); break;      // Caps Lock
    case 0x46:
    case 0x48: press(7, 4); break;      // PrintScreen / Pause -> STOP
    case 0x49: press(8, 2); break;      // Insert
    case 0x4a: press(8, 1); break;      // Home
    case 0x4c: press(8, 3); break;      // Delete
    case 0x4d: press(7, 6); break;      // End -> SELECT
    case 0x4f: press(8, 7); break;      // vpravo
    case 0x50: press(8, 4); break;      // vlevo
    case 0x51: press(8, 6); break;      // dolů
    case 0x52: press(8, 5); break;      // nahoru
    case 0x58: press(7, 7); break;      // Enter na numerické
    case 0x59: press(0, 1); break;      // numerická 1..9, 0
    case 0x5a: press(0, 2); break;
    case 0x5b: press(0, 3); break;
    case 0x5c: press(0, 4); break;
    case 0x5d: press(0, 5); break;
    case 0x5e: press(0, 6); break;
    case 0x5f: press(0, 7); break;
    case 0x60: press(1, 0); break;
    case 0x61: press(1, 1); break;
    case 0x62: press(0, 0); break;
    case 0x63: press(2, 3); break;      // numerická tečka
    default: break;
    }
}

void msx1_keyboard_reset(void) {
    memset(rows, 0xff, sizeof rows);
}

void msx1_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    memset(rows, 0xff, sizeof rows);
    if (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) press(6, 0);
    if (modifiers & HID_MOD_CTRL)                      press(6, 1);
    if (modifiers & HID_MOD_LALT)                      press(6, 2);  // GRAPH
    if (modifiers & HID_MOD_RALT)                      press(6, 4);  // CODE

    for (unsigned i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i]) press_usage(keycodes[i]);
}

uint8_t msx1_keyboard_row(int row) {
    if (row < 0 || row >= MSX1_KEY_ROWS) return 0xffu;
    return rows[row];
}
