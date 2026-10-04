// =====================================================================
// matrix_keyboard.c — scanner maticové klávesnice (viz matrix_keyboard.h)
// =====================================================================
#include "matrix_keyboard.h"

// PlatformIO přeloží celý src/, takže se soubor jako tinyusb_*_source.c
// vyřadí sám, když deska matici nemá.
#if defined(PICOM8_KEYBOARD_MATRIX) && PICOM8_KEYBOARD_MATRIX

#include "pico/stdlib.h"
#include "hardware/gpio.h"

#include "hid_keys.h"
#include "usb_keyboard_input.h"

#define MK_COLS 6
#define MK_ROWS 6

#ifndef PICOM8_MATRIX_COL_PINS
#define PICOM8_MATRIX_COL_PINS { 20, 21, 22, 26, 27, 28 }
#endif

// Bit 0 reportu = první pin v poli. Pořadí je z MCUME, ne podle čísel.
#ifndef PICOM8_MATRIX_ROW_PINS
#define PICOM8_MATRIX_ROW_PINS { 15, 17, 14, 16, 18, 19 }
#endif

// LED indikace vrstvy F; 255 = deska LED nemá.
#ifndef PICOM8_MATRIX_LED_PIN
#define PICOM8_MATRIX_LED_PIN 25
#endif

// Než se sloupec ustálí. Řádky mají jen vnitřní pull-up ~50k.
#ifndef PICOM8_MATRIX_SETTLE_US
#define PICOM8_MATRIX_SETTLE_US 3
#endif

#ifndef PICOM8_MATRIX_PERIOD_US
#define PICOM8_MATRIX_PERIOD_US 2000
#endif

// Jak dlouho držet ALT, aby přepnul vrstvu F.
#ifndef PICOM8_MATRIX_STICKY_MS
#define PICOM8_MATRIX_STICKY_MS 600
#endif

static const uint8_t col_pins[MK_COLS] = PICOM8_MATRIX_COL_PINS;
static const uint8_t row_pins[MK_ROWS] = PICOM8_MATRIX_ROW_PINS;

// --- tabulky kláves --------------------------------------------------
// Index [bit řádku][sloupec]. Nízký bajt je HID usage, příznaky výš.
#define MK_NONE   0x0000u
#define MK_SHIFT  0x0100u          // vrstvová klávesa SHIFT (nebo Ctrl)
#define MK_ALT    0x0200u          // vrstvová klávesa ALT / FN
#define MK_S(u)   (0x8000u | (u))  // usage, kterou je nutné poslat se Shiftem
#define MK_USAGE(e) ((uint8_t)((e) & 0xFFu))
#define MK_IS_KEY(e) (((e) & 0x03FFu) != 0 && !((e) & 0x0300u))

// Rozložení odpovídá potiskům PicoMputeru:
//   q w e r t y u i o p DEL        (DEL je 11. klávesa horní řady)
//     a s d f g h j k l ENTER
//     z x c v b n m . SPACE
//   SHIFT, ALT a kurzory jsou v posledním sloupci.
static const uint16_t layer_base[MK_ROWS][MK_COLS] = {
    /* GP15 */ { 0x28, 0x0F, 0x0E, 0x0D, 0x0B, 0x50 },  // ENTER l k j h <-
    /* GP17 */ { 0x2A, 0x1D, 0x1B, 0x06, 0x19, 0x4F },  // BKSP  z x c v ->
    /* GP14 */ { 0x2C, 0x37, 0x10, 0x11, 0x05, 0x51 },  // SPACE . m n b v
    /* GP16 */ { 0x13, 0x12, 0x0C, 0x18, 0x1C, 0x52 },  // p o i u y ^
    /* GP18 */ { 0x04, 0x16, 0x07, 0x09, 0x0A, MK_SHIFT },
    /* GP19 */ { 0x14, 0x1A, 0x08, 0x15, 0x17, MK_ALT   },
};

// FN: číslice na horní řadě, symboly pod nimi (MCUME key_map2). Enter
// zůstává Enterem, ať se dá potvrdit i se drženým ALT.
static const uint16_t layer_fn[MK_ROWS][MK_COLS] = {
    /* GP15 */ { 0x28,     0x2D,      MK_S(0x25), MK_S(0x24), MK_S(0x2E), 0x50 },
    /* GP17 */ { 0x4C,     MK_S(0x26), MK_S(0x27), MK_S(0x38), 0x38,      0x4F },
    /* GP14 */ { MK_S(0x33), 0x36,    MK_S(0x37), MK_S(0x36), MK_S(0x34), 0x51 },
    /* GP16 */ { 0x27,     0x26,      0x25,       0x24,       0x23,       0x52 },
    /* GP18 */ { MK_S(0x1E), MK_S(0x1F), MK_S(0x20), MK_S(0x21), MK_S(0x22), MK_SHIFT },
    /* GP19 */ { 0x1E,     0x1F,      0x20,       0x21,       0x22,       MK_ALT   },
};

// F: F1–F12, Esc, Tab, ';', '=' and menu on M (Scroll Lock).
// SHIFT acts as the machine's Ctrl; menu needs no SHIFT or modifier.
static const uint16_t layer_fkeys[MK_ROWS][MK_COLS] = {
    /* GP15 */ { 0x29, MK_NONE, MK_NONE, MK_NONE, MK_NONE, 0x50 },  // ESC
    /* GP17 */ { 0x44, MK_NONE, MK_NONE, MK_NONE, MK_NONE, 0x4F },  // F11
    /* GP14 */ { 0x2E, 0x33, HID_SCROLL_LOCK, MK_NONE, MK_NONE, 0x51 },  // '=' ';' menu(M)
    /* GP16 */ { 0x43, 0x42, 0x41, 0x40, 0x3F, 0x52 },  // F10 F9 F8 F7 F6
    /* GP18 */ { 0x45, 0x2B, MK_NONE, MK_NONE, MK_NONE, MK_SHIFT },  // F12 TAB
    /* GP19 */ { 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, MK_ALT   },  // F1..F5
};

// --- stav ------------------------------------------------------------
static uint8_t  raw[MK_COLS];         // poslední sken
static uint8_t  stable[MK_COLS];      // sken potvrzený dvakrát za sebou
static uint32_t next_scan_us;
static bool     sticky_fkeys;
static bool     alt_was_held;
static bool     alt_used;             // s ALT se stiskla i jiná klávesa
static uint32_t alt_press_ms;

static void set_led(bool on) {
#if PICOM8_MATRIX_LED_PIN < 30
    gpio_put(PICOM8_MATRIX_LED_PIN, on);
#else
    (void)on;
#endif
}

void matrix_keyboard_init(void) {
    for (unsigned c = 0; c < MK_COLS; ++c) {
        gpio_init(col_pins[c]);
        gpio_put(col_pins[c], 0);
        gpio_set_dir(col_pins[c], GPIO_IN);   // nevybraný sloupec plave
        gpio_disable_pulls(col_pins[c]);
    }
    for (unsigned r = 0; r < MK_ROWS; ++r) {
        gpio_init(row_pins[r]);
        gpio_set_dir(row_pins[r], GPIO_IN);
        gpio_pull_up(row_pins[r]);
    }
#if PICOM8_MATRIX_LED_PIN < 30
    gpio_init(PICOM8_MATRIX_LED_PIN);
    gpio_set_dir(PICOM8_MATRIX_LED_PIN, GPIO_OUT);
#endif
    set_led(false);
    next_scan_us = time_us_32();
    usb_keyboard_input_clear_report();
}

// Sloupec se spíná do nuly, řádky se čtou proti pull-upu. Mimo svůj
// okamžik sloupec plave, takže matice nepotřebuje diody.
static void scan_matrix(uint8_t out[MK_COLS]) {
    for (unsigned c = 0; c < MK_COLS; ++c) {
        gpio_set_dir(col_pins[c], GPIO_OUT);
        busy_wait_us_32(PICOM8_MATRIX_SETTLE_US);

        uint8_t bits = 0;
        for (unsigned r = 0; r < MK_ROWS; ++r)
            if (!gpio_get(row_pins[r])) bits |= (uint8_t)(1u << r);

        gpio_set_dir(col_pins[c], GPIO_IN);
        out[c] = bits;
    }
}

static const uint16_t (*active_layer(bool alt_held))[MK_COLS] {
    if (sticky_fkeys) return layer_fkeys;
    if (alt_held)     return layer_fn;
    return layer_base;
}

// Vrstvové klávesy mají ve všech vrstvách stejné místo, takže se hledají
// v základní tabulce.
static void read_layer_keys(const uint8_t m[MK_COLS],
                            bool *shift_held, bool *alt_held) {
    *shift_held = false;
    *alt_held = false;
    for (unsigned c = 0; c < MK_COLS; ++c)
        for (unsigned r = 0; r < MK_ROWS; ++r) {
            if (!(m[c] & (1u << r))) continue;
            if (layer_base[r][c] == MK_SHIFT) *shift_held = true;
            if (layer_base[r][c] == MK_ALT)   *alt_held = true;
        }
}

static void publish(const uint8_t m[MK_COLS]) {
    bool shift_held, alt_held;
    read_layer_keys(m, &shift_held, &alt_held);

    const uint16_t (*layer)[MK_COLS] = active_layer(alt_held);
    uint8_t keycodes[6] = { 0 };
    unsigned n = 0;
    uint8_t modifiers = 0;
    bool any_plain = false;

    for (unsigned c = 0; c < MK_COLS; ++c)
        for (unsigned r = 0; r < MK_ROWS; ++r) {
            if (!(m[c] & (1u << r))) continue;
            uint16_t entry = layer[r][c];
            if (!MK_IS_KEY(entry)) continue;       // SHIFT / ALT / prázdno
            any_plain = true;
            if (entry & 0x8000u) modifiers |= HID_MOD_LSHIFT;
            if (n < 6) keycodes[n++] = MK_USAGE(entry);
        }

    // Ve vrstvě F je SHIFT Ctrl, jinak obyčejný Shift.
    if (shift_held)
        modifiers |= sticky_fkeys ? HID_MOD_LCTRL : HID_MOD_LSHIFT;

    // Přepnutí vrstvy F: ALT držený sám dost dlouho.
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    if (alt_held && !alt_was_held) {
        alt_press_ms = now_ms;
        alt_used = false;
    }
    if (alt_held && (any_plain || shift_held)) alt_used = true;
    if (!alt_held && alt_was_held && !alt_used &&
        (now_ms - alt_press_ms) >= PICOM8_MATRIX_STICKY_MS) {
        sticky_fkeys = !sticky_fkeys;
        set_led(sticky_fkeys);
    }
    alt_was_held = alt_held;

    usb_keyboard_input_set_report(modifiers, keycodes);
}

void matrix_keyboard_task(void) {
    uint32_t now = time_us_32();
    if ((int32_t)(now - next_scan_us) < 0) return;
    next_scan_us = now + PICOM8_MATRIX_PERIOD_US;

    uint8_t fresh[MK_COLS];
    scan_matrix(fresh);

    // Report se pošle, až dva skeny za sebou souhlasí — to vyřídí
    // zákmity kontaktů bez časovače na každou klávesu.
    bool same = true;
    for (unsigned c = 0; c < MK_COLS; ++c)
        if (fresh[c] != raw[c]) same = false;
    for (unsigned c = 0; c < MK_COLS; ++c) raw[c] = fresh[c];
    if (!same) return;

    bool changed = false;
    for (unsigned c = 0; c < MK_COLS; ++c)
        if (stable[c] != fresh[c]) changed = true;
    if (!changed) return;

    for (unsigned c = 0; c < MK_COLS; ++c) stable[c] = fresh[c];
    publish(stable);
}

#endif
