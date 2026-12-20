// Mato keyboard, after the Mato webulator (web.js).
//
// The 8255 selects a column on PA (active 0, columns 0-6) and reads the rows
// on PB (active 0). EOL is wired to PB7 outside the matrix, so it reads for
// any column; STOP, SHIFT and CNT are PC4, PC5 and PC6 (active 0).
//
// Where each character sits comes from the monitor's own decoding table at
// 83F2h: 7 rows of 25 bytes, [row bit][7 codes][0][7 with SHIFT][0]
// [7 with CNT][0], the index being the column.
//
// PC keys map by position, so the PC layout does not matter: letters as on
// Mato's QWERTZ keyboard (the US Y position is Z), Shift gives lower case and
// the Mato symbols on the digit row, Ctrl is CNT. Arrows keep Shift; Home,
// End, Insert, Delete and F1-F10 are the CNT combinations Mato uses for them.
#include "pmd85.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"

#include <string.h>

#define KEY_TABLE   0x03f2u     // offset of 83F2h in the 16 KB ROM
#define KEY_ROWS    7u
#define KEY_COLS    7u

enum { MOD_NONE = 0, MOD_SHIFT, MOD_CNT, MOD_HOST };

// Character code -> column (bits 4-6) and row index + 1 (bits 0-3); 0 = none.
static uint8_t key_pos[128];
static uint8_t key_row_bit[KEY_ROWS];
static uint8_t columns[8];      // pressed row bits per column
static uint8_t port_c;          // PC4-PC6 inputs, active 0
static uint8_t eol;

void mato_keyboard_init(const uint8_t *rom) {
    uint8_t best_mod[128];
    memset(key_pos, 0, sizeof key_pos);
    memset(best_mod, 0xff, sizeof best_mod);
    for (unsigned r = 0; r < KEY_ROWS; ++r) {
        const uint8_t *row = rom + KEY_TABLE + r * 25u;
        key_row_bit[r] = row[0];
        for (unsigned mod = 0; mod < 3; ++mod)
            for (unsigned c = 0; c < KEY_COLS; ++c) {
                uint8_t code = row[1 + mod * 8 + c];
                // The lowest modifier wins, as in the webulator.
                if (code < 128 && mod < best_mod[code]) {
                    best_mod[code] = (uint8_t)mod;
                    key_pos[code] = (uint8_t)((c << 4) | (r + 1));
                }
            }
    }
}

void mato_keyboard_reset(void) {
    memset(columns, 0, sizeof columns);
    port_c = 0x70;
    eol = 0;
}

// Positional character of a PC key (US positions), 0 if none.
static uint8_t position_char(uint8_t usage) {
    if (usage >= 0x04 && usage <= 0x1d) {
        uint8_t c = (uint8_t)('A' + usage - 0x04);
        return c == 'Y' ? 'Z' : c == 'Z' ? 'Y' : c;
    }
    if (usage >= 0x1e && usage <= 0x26) return (uint8_t)('1' + usage - 0x1e);
    switch (usage) {
    case 0x27: return '0';
    case 0x2c: return ' ';
    case 0x2d: return '-';          // Mato row 1: ... 0 - backslash
    case 0x2e: return '\\';
    case 0x31: return '\\';
    case 0x2f: return '@';          // right of P
    case 0x33: return ';';          // right of L: ; :
    case 0x34: return ':';
    case 0x36: return ',';
    case 0x37: return '.';
    case 0x38: return '/';
    default: return 0;
    }
}

// PC key -> Mato character and the modifier it needs (MOD_HOST = the PC's
// own Shift/Ctrl). Returns 0 for keys that are not in the matrix.
static uint8_t key_code(uint8_t usage, int shift, unsigned *mod) {
    *mod = MOD_HOST;
    if (usage >= 0x3a && usage <= 0x43) {           // F1-F10 = CNT+1..0
        *mod = MOD_CNT;
        return (uint8_t)(usage == 0x43 ? '0' : '1' + usage - 0x3a);
    }
    switch (usage) {
    case 0x50: *mod = shift ? MOD_SHIFT : MOD_NONE; return 0x08;  // left
    case 0x2a: *mod = MOD_NONE; return 0x08;                      // Backspace = left
    case 0x4f: *mod = shift ? MOD_SHIFT : MOD_NONE; return 0x18;  // right
    case 0x52: *mod = shift ? MOD_SHIFT : MOD_NONE; return 0x11;  // up
    case 0x51: *mod = shift ? MOD_SHIFT : MOD_NONE; return 0x13;  // down
    case 0x4a: *mod = MOD_CNT; return 0x0c;         // Home = BGNL (CNT+up)
    case 0x4d: *mod = MOD_CNT; return 0x03;         // End = ENDL (CNT+right)
    case 0x49: *mod = MOD_CNT; return 0x1c;         // Insert = INST (CNT+M)
    case 0x4c: *mod = MOD_CNT; return 0x1d;         // Delete = DELT (CNT+N)
    default: return position_char(usage);
    }
}

void mato_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    const int host_shift = (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) != 0;
    const int host_cnt = (modifiers & HID_MOD_CTRL) != 0;
    int matrix = 0, shift = 0, cnt = 0, stop = 0;

    memset(columns, 0, sizeof columns);
    eol = 0;
    for (unsigned i = 0; i < sizeof keycodes; ++i) {
        uint8_t usage = keycodes[i];
        if (!usage) continue;
        if (usage == 0x28 || usage == 0x58) { eol = 1; continue; }  // Enter
        if (usage == 0x29) { stop = 1; continue; }                  // Esc = STOP
        unsigned mod;
        uint8_t code = key_code(usage, host_shift, &mod);
        uint8_t pos = code < 128 ? key_pos[code] : 0;
        if (!pos) continue;
        columns[pos >> 4] |= key_row_bit[(pos & 15u) - 1u];
        matrix = 1;
        if (mod == MOD_HOST) mod = host_cnt ? MOD_CNT : host_shift ? MOD_SHIFT : MOD_NONE;
        if (mod == MOD_SHIFT) shift = 1;
        if (mod == MOD_CNT) cnt = 1;
    }
    // A matrix key brings its own modifier; alone, Shift and Ctrl pass through.
    if (!matrix) { shift = host_shift; cnt = host_cnt; }
    port_c = (uint8_t)((stop ? 0 : 0x10) | (shift ? 0 : 0x20) | (cnt ? 0 : 0x40));
}

uint8_t mato_keyboard_read_b(uint8_t port_a) {
    uint8_t rows = eol ? 0x80u : 0u;
    const uint8_t select = (uint8_t)~port_a;
    for (unsigned c = 0; c < 8; ++c)
        if (select & (1u << c)) rows |= columns[c];
    return (uint8_t)~rows;
}

uint8_t mato_keyboard_read_c(void) { return port_c; }
