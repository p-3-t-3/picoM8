// Klávesnice SORD M5: HID report -> maticové řádky 0-6 (aktivní v jedničce)
// a joystick na portu 37. Vstup čte ze společného HID reportu
// usb_keyboard_input.c.
//
// Kurzorové šipky posílá M5 jako CTRL + znak, joystick je čtyřsměrka
// na numerické klávesnici (2/4/6/8) s tlačítkem 5.
#include "sordm5.h"
#include "../../platform/hid_keys.h"
#include "../../platform/usb_keyboard_input.h"
#include "../../platform/joystick.h"

#include <string.h>

// Kódy kláves matice: index = pořadí v tabulce níž.
typedef enum {
    K_CTRL = 0, K_FUNC, K_LSHIFT, K_RSHIFT, K_SPACE, K_ENTER,
    K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8,
    K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I,
    K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K,
    K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_COMMA,
    K_9, K_0, K_MINUS, K_CARET, K_PERIOD, K_SLASH, K_UNDERSCORE, K_BACKSLASH,
    K_O, K_P, K_AT, K_LBRACKET, K_L, K_SEMICOLON, K_COLON, K_RBRACKET,
    K_COUNT
} sordm5_key_t;

#define ROW_BIT(row, bit) (uint8_t)(((row) << 4) | (bit))

// Tlačítka joysticku nemají vlastní vstup: port 37h nese jen směry obou
// joysticků a tlačítka jsou zapojená paralelně ke klávesám 1 a 2
// (ověřeno hrou, která střílí na „1“; „2“ je zatím předpoklad).
// Proto je MAME ani neemuluje — z pohledu stroje jsou to klávesy.
#define K_JOY_TRIG1 K_1
#define K_JOY_TRIG2 K_2

static const uint8_t key_map[K_COUNT] = {
    [K_CTRL] = ROW_BIT(0, 0), [K_FUNC] = ROW_BIT(0, 1),
    [K_LSHIFT] = ROW_BIT(0, 2), [K_RSHIFT] = ROW_BIT(0, 3),
    [K_SPACE] = ROW_BIT(0, 6), [K_ENTER] = ROW_BIT(0, 7),

    [K_1] = ROW_BIT(1, 0), [K_2] = ROW_BIT(1, 1), [K_3] = ROW_BIT(1, 2),
    [K_4] = ROW_BIT(1, 3), [K_5] = ROW_BIT(1, 4), [K_6] = ROW_BIT(1, 5),
    [K_7] = ROW_BIT(1, 6), [K_8] = ROW_BIT(1, 7),

    [K_Q] = ROW_BIT(2, 0), [K_W] = ROW_BIT(2, 1), [K_E] = ROW_BIT(2, 2),
    [K_R] = ROW_BIT(2, 3), [K_T] = ROW_BIT(2, 4), [K_Y] = ROW_BIT(2, 5),
    [K_U] = ROW_BIT(2, 6), [K_I] = ROW_BIT(2, 7),

    [K_A] = ROW_BIT(3, 0), [K_S] = ROW_BIT(3, 1), [K_D] = ROW_BIT(3, 2),
    [K_F] = ROW_BIT(3, 3), [K_G] = ROW_BIT(3, 4), [K_H] = ROW_BIT(3, 5),
    [K_J] = ROW_BIT(3, 6), [K_K] = ROW_BIT(3, 7),

    [K_Z] = ROW_BIT(4, 0), [K_X] = ROW_BIT(4, 1), [K_C] = ROW_BIT(4, 2),
    [K_V] = ROW_BIT(4, 3), [K_B] = ROW_BIT(4, 4), [K_N] = ROW_BIT(4, 5),
    [K_M] = ROW_BIT(4, 6), [K_COMMA] = ROW_BIT(4, 7),

    [K_9] = ROW_BIT(5, 0), [K_0] = ROW_BIT(5, 1), [K_MINUS] = ROW_BIT(5, 2),
    [K_CARET] = ROW_BIT(5, 3), [K_PERIOD] = ROW_BIT(5, 4),
    [K_SLASH] = ROW_BIT(5, 5), [K_UNDERSCORE] = ROW_BIT(5, 6),
    [K_BACKSLASH] = ROW_BIT(5, 7),

    [K_O] = ROW_BIT(6, 0), [K_P] = ROW_BIT(6, 1), [K_AT] = ROW_BIT(6, 2),
    [K_LBRACKET] = ROW_BIT(6, 3), [K_L] = ROW_BIT(6, 4),
    [K_SEMICOLON] = ROW_BIT(6, 5), [K_COLON] = ROW_BIT(6, 6),
    [K_RBRACKET] = ROW_BIT(6, 7),
};

// Kódy jsou seřazené podle matice, ne podle abecedy, proto písmena
// potřebují vlastní tabulku.
static const uint8_t letter_key[26] = {
    K_A, K_B, K_C, K_D, K_E, K_F, K_G, K_H, K_I, K_J, K_K, K_L, K_M,
    K_N, K_O, K_P, K_Q, K_R, K_S, K_T, K_U, K_V, K_W, K_X, K_Y, K_Z,
};

static uint8_t rows[SORDM5_KEY_ROWS];
static uint8_t joystick;

static void press(sordm5_key_t key) {
    uint8_t entry = key_map[key];
    rows[entry >> 4] |= (uint8_t)(1u << (entry & 0x0fu));
}

static void press_shifted(sordm5_key_t key) {
    press(K_LSHIFT);
    press(key);
}

// Znak tak, jak ho vidí M5: písmena bez SHIFTu jsou malá.
static void press_ascii(char ch) {
    if (ch >= 'a' && ch <= 'z') { press((sordm5_key_t)letter_key[ch - 'a']); return; }
    if (ch >= 'A' && ch <= 'Z') { press_shifted((sordm5_key_t)letter_key[ch - 'A']); return; }
    if (ch >= '1' && ch <= '8') { press((sordm5_key_t)(K_1 + (ch - '1'))); return; }

    switch (ch) {
    case '0': press(K_0); break;
    case '9': press(K_9); break;
    case ' ': press(K_SPACE); break;
    case '\r': case '\n': press(K_ENTER); break;

    case '!': press_shifted(K_1); break;
    case '"': press_shifted(K_2); break;
    case '#': press_shifted(K_3); break;
    case '$': press_shifted(K_4); break;
    case '%': press_shifted(K_5); break;
    case '&': press_shifted(K_6); break;
    case '\'': press_shifted(K_7); break;
    case '(': press_shifted(K_8); break;
    case ')': press_shifted(K_9); break;

    case '-': press(K_MINUS); break;
    case '=': press_shifted(K_MINUS); break;
    case '^': press(K_CARET); break;
    case '~': press_shifted(K_CARET); break;
    case '.': press(K_PERIOD); break;
    case '>': press_shifted(K_PERIOD); break;
    case '/': press(K_SLASH); break;
    case '?': press_shifted(K_SLASH); break;
    case '_': press(K_UNDERSCORE); break;
    case '\\': press(K_BACKSLASH); break;
    case '|': press_shifted(K_BACKSLASH); break;
    case ',': press(K_COMMA); break;
    case '<': press_shifted(K_COMMA); break;
    case '@': press(K_AT); break;
    case '`': press_shifted(K_AT); break;
    case '[': press(K_LBRACKET); break;
    case '{': press_shifted(K_LBRACKET); break;
    case ';': press(K_SEMICOLON); break;
    case '+': press_shifted(K_SEMICOLON); break;
    case ':': press(K_COLON); break;
    case '*': press_shifted(K_COLON); break;
    case ']': press(K_RBRACKET); break;
    case '}': press_shifted(K_RBRACKET); break;
    default: break;
    }
}

static void press_ascii_pair(int shift, char plain, char shifted) {
    press_ascii(shift ? shifted : plain);
}

static void press_usage(int shift, uint8_t usage) {
    if (usage >= 0x04u && usage <= 0x1du) {         // A-Z
        char ch = (char)('a' + (usage - 0x04u));
        press_ascii(shift ? (char)(ch - 'a' + 'A') : ch);
        return;
    }
    if (usage >= 0x1eu && usage <= 0x25u) {         // 1-8
        static const char plain[] = "12345678";
        static const char shifted[] = "!\"#$%&'(";
        press_ascii_pair(shift, plain[usage - 0x1eu], shifted[usage - 0x1eu]);
        return;
    }
    if (usage >= 0x59u && usage <= 0x61u) {         // numerická 1-9
        // 2/4/6/8 a 5 jsou joystick (viz joystick_from_report), ne číslice:
        // jinak by každý pohyb joystickem psal do hry i číslo.
        if (usage == 0x5au || usage == 0x5cu || usage == 0x5du ||
            usage == 0x5eu || usage == 0x60u) return;
        press_ascii((char)('1' + (usage - 0x59u)));
        return;
    }

    switch (usage) {
    case 0x26: press_ascii_pair(shift, '9', ')'); break;
    case 0x27: press_ascii('0'); break;
    case HID_ENTER: case HID_KP_ENTER: press(K_ENTER); break;
    case 0x2a: press(K_CTRL); press(K_H); break;    // Backspace = CTRL+H
    case 0x2b: press(K_FUNC); break;                // Tab = FUNC
    case 0x2c: press(K_SPACE); break;
    case 0x2d: press_ascii_pair(shift, '-', '='); break;
    case 0x2e: press_ascii_pair(shift, '^', '~'); break;
    case 0x2f: press_ascii_pair(shift, '@', '`'); break;
    case 0x30: press_ascii_pair(shift, '[', '{'); break;
    case 0x31: press_ascii_pair(shift, ']', '}'); break;
    case 0x33: press_ascii_pair(shift, ';', '+'); break;
    case 0x34: press_ascii_pair(shift, ':', '*'); break;
    case 0x35: press_ascii('_'); break;
    case 0x36: press_ascii_pair(shift, ',', '<'); break;
    case 0x37: press_ascii_pair(shift, '.', '>'); break;
    case 0x38: press_ascii_pair(shift, '/', '?'); break;

    case 0x54: press_ascii('/'); break;
    case 0x55: press_ascii('*'); break;
    case 0x56: press_ascii('-'); break;
    case 0x57: press_ascii('+'); break;
    case 0x62: press(K_JOY_TRIG2); break;          // numerická 0 = tlačítko 2
    case 0x63: press_ascii('.'); break;
    case 0x67: press_ascii('='); break;

    // Kurzor: M5 je čte jako CTRL + znak.
    case HID_RIGHT: press(K_CTRL); press(K_COLON); break;
    case HID_LEFT:  press(K_CTRL); press(K_SEMICOLON); break;
    case HID_DOWN:  press(K_CTRL); press(K_SLASH); break;
    case HID_UP:    press(K_CTRL); press(K_AT); break;
    default: break;
    }
}

// Joystick 1 na numerické klávesnici: 8 nahoru, 2 dolů, 4 vlevo, 6 vpravo,
// 5 nebo levý Alt je tlačítko 1 = klávesa 1 (numerická 0 je tlačítko 2
// = klávesa 2, řeší ji press_usage). Vrací bity platformy (joystick.h), stejné jako fyzický
// joystick na HATu, takže se oba zdroje dají sloučit.
static uint8_t joystick_from_report(uint8_t modifiers,
                                    const uint8_t keycodes[6]) {
    uint8_t value = 0;
    for (unsigned i = 0; i < 6; ++i) {
        switch (keycodes[i]) {
        case 0x60: value |= JOYSTICK_UP;    break;  // KP 8
        case 0x5a: value |= JOYSTICK_DOWN;  break;  // KP 2
        case 0x5c: value |= JOYSTICK_LEFT;  break;  // KP 4
        case 0x5e: value |= JOYSTICK_RIGHT; break;  // KP 6
        case 0x5d: value |= JOYSTICK_FIRE;  break;  // KP 5 = tlačítko 1
        default: break;
        }
    }
    if (modifiers & HID_MOD_LALT) value |= JOYSTICK_FIRE;
    return value;
}

// Port 37h (MAME m5.cpp „JOY“): bity 0–3 joystick 1, bity 4–7 joystick 2,
// v obou nibblech pořadí vpravo, nahoru, vlevo, dolů. Tlačítka v portu
// nejsou — dřív se „fire“ posílalo na bit 4, což je ve skutečnosti
// „vpravo“ druhého joysticku. Klid je 0x00 (Super Cobra to potřebuje).
static uint8_t m5_port37(uint8_t platform) {
    uint8_t v = 0;
    if (platform & JOYSTICK_RIGHT) v |= 0x01u;
    if (platform & JOYSTICK_UP)    v |= 0x02u;
    if (platform & JOYSTICK_LEFT)  v |= 0x04u;
    if (platform & JOYSTICK_DOWN)  v |= 0x08u;
    return v;
}

void sordm5_keyboard_reset(void) {
    memset(rows, 0, sizeof rows);
    joystick = 0;
}

void sordm5_keyboard_update(void) {
    uint8_t modifiers;
    uint8_t keycodes[6];
    usb_keyboard_input_get_machine_report(&modifiers, keycodes);

    memset(rows, 0, sizeof rows);
    int shift = (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) != 0;
    if (shift) press(K_LSHIFT);
    if (modifiers & HID_MOD_CTRL) press(K_CTRL);

    for (unsigned i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i]) press_usage(shift, keycodes[i]);

    uint8_t joy = joystick_from_report(modifiers, keycodes) | joystick_read();
    joystick = m5_port37(joy);
    if (joy & JOYSTICK_FIRE) press(K_JOY_TRIG1);
}

uint8_t sordm5_keyboard_row(int row) {
    if (row < 0 || row >= SORDM5_KEY_ROWS) return 0;
    return rows[row];
}

uint8_t sordm5_joystick(void) { return joystick; }
