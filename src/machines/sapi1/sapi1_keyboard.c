#include "sapi1.h"
#include "../../platform/usb_keyboard_input.h"
#include "../../platform/hid_keys.h"
#include <string.h>

static const uint8_t unshifted[40] = {
    '0','P',13,8,'1','Q','A',14, '9','O','L',' ','2','W','S','Z',
    '8','I','K','M','3','E','D','X', '7','U','J','N','4','R','F','C',
    '6','Y','H','B','5','T','G','V'
};
static const uint8_t shifted[40] = {
    ')',127,13,8,'!','Q','A',14, '(','#','=',' ','?','W','S','Z',
    '>','@','*','.','"','E','&','X', '<',':','-',',','$','%','\\','[',
    '\'','/','+',';','^','T','_',']'
};

static void matrix_key(unsigned index, int pressed) {
    unsigned column = index / 8;
    uint8_t mask = (uint8_t)(1u << (7 - index % 8));
    if (pressed) sapi1->matrix[column] |= mask;
    else sapi1->matrix[column] &= (uint8_t)~mask;
}

int sapi1_key(unsigned ascii, int pressed) {
    if (ascii >= 'a' && ascii <= 'z') ascii -= 'a' - 'A';
    for (unsigned pass = 0; pass < 2; ++pass) {
        const uint8_t *codes = pass ? shifted : unshifted;
        for (unsigned i = 0; i < 40; ++i) {
            if (i == 7 || codes[i] != ascii) continue;
            matrix_key(i, pressed);
            if (pass) matrix_key(7, pressed);
            return 1;
        }
    }
    return 0;
}

static unsigned hid_character(uint8_t key, int shift, int ctrl) {
    if (key >= 4 && key <= 0x1d) return ctrl ? key - 3 : 'A' + key - 4;
    if (key >= 0x1e && key <= 0x27) {
        static const char plain[] = "1234567890", upper[] = "!@#$%^&*()";
        return (unsigned char)(shift ? upper : plain)[key - 0x1e];
    }
    switch (key) {
    case HID_ENTER: case HID_KP_ENTER: return 13;
    case HID_ESC: return 27;
    case 0x2a: return 8;
    case 0x2b: return 9;
    case 0x2c: return ' ';
    case 0x4c: return 127;
    default: break;
    }
    if (key >= 0x2d && key <= 0x38) {
        static const char plain[] = "-=[]\\#;'`,./";
        static const char upper[] = "_+{}|~:\"~<>?";
        return (unsigned char)(shift ? upper : plain)[key - 0x2d];
    }
    return 0;
}

void sapi1_keyboard_update(void) {
    uint8_t modifiers, keys[6];
    usb_keyboard_input_get_machine_report(&modifiers, keys);
    int ank1 = !sapi1->config.keyboard_consul;
    int reset_held = 0;
    for (unsigned i = 0; ank1 && i < 6; ++i)
        if (keys[i] == HID_F8) reset_held = 1;
    /* RES is a physical reset, handled on the emulation core once per press. */
    if (reset_held && !sapi1->input_reset) sapi1_bus_reset(0);
    sapi1->input_reset = (uint8_t)reset_held;
    memset(sapi1->matrix, 0, sizeof sapi1->matrix);
    sapi1->auxiliary = 0;
    int shift = (modifiers & (HID_MOD_LSHIFT | HID_MOD_RSHIFT)) != 0;
    for (unsigned i = 0; i < 6; ++i) {
        uint8_t key = keys[i];
        if (ank1 && (key == HID_F5 || key == HID_F7)) sapi1->auxiliary |= 0x80;
        if (ank1 && (key == HID_F6 || key == HID_F7)) sapi1->auxiliary |= 0x40;
        unsigned ascii = hid_character(key, shift, (modifiers & HID_MOD_CTRL) != 0);
        if (!ascii) continue;
        if (sapi1->config.keyboard_consul) {
            int held = 0;
            for (unsigned j = 0; j < 6; ++j) if (sapi1->previous_keys[j] == key) held = 1;
            if (!held) sapi1_consul_char((uint8_t)ascii);
        } else sapi1_key(ascii, 1);
    }
    memcpy(sapi1->previous_keys, keys, sizeof keys);
}
