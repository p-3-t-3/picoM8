// Sdílená schránka na poslední HID report.
//
// USB host běží na Core 1 a zapisuje sem; stroj si report na Core 0
// vyzvedne a přeloží do své klávesnicové matice. Překlad je záměrně
// v machines/<stroj>/, protože matice Ondry, SORDu a MSX nemají nic
// společného — tady zůstává jen to, co je pro všechny stejné.
#include "usb_keyboard_input.h"
#include "hid_keys.h"
#include "pico/critical_section.h"

#include <string.h>

static uint8_t report_modifiers;
static uint8_t report_keycodes[6];
static critical_section_t report_lock;
static int report_lock_ready;

void usb_keyboard_input_init(void) {
    if (!report_lock_ready) {
        critical_section_init(&report_lock);
        report_lock_ready = 1;
    }
    usb_keyboard_input_clear_report();
}

void usb_keyboard_input_set_report(uint8_t modifiers,
                                   const uint8_t keycodes[6]) {
    critical_section_enter_blocking(&report_lock);
    report_modifiers = modifiers;
    if (keycodes) memcpy(report_keycodes, keycodes, sizeof report_keycodes);
    else memset(report_keycodes, 0, sizeof report_keycodes);
    critical_section_exit(&report_lock);
}

void usb_keyboard_input_clear_report(void) {
    if (report_lock_ready) critical_section_enter_blocking(&report_lock);
    report_modifiers = 0;
    memset(report_keycodes, 0, sizeof report_keycodes);
    if (report_lock_ready) critical_section_exit(&report_lock);
}

void usb_keyboard_input_get_report(uint8_t *modifiers, uint8_t keycodes[6]) {
    critical_section_enter_blocking(&report_lock);
    if (modifiers) *modifiers = report_modifiers;
    if (keycodes) memcpy(keycodes, report_keycodes, sizeof report_keycodes);
    critical_section_exit(&report_lock);
}

void usb_keyboard_input_get_machine_report(uint8_t *modifiers,
                                           uint8_t keycodes[6]) {
    uint8_t mods;
    uint8_t keys[6];
    usb_keyboard_input_get_report(&mods, keys);

    for (unsigned i = 0; i < sizeof keys; ++i) {
        if (keys[i] == PICOM8_HOTKEY_MENU) {
            keys[i] = 0; // Dedicated menu key: consume every report until release.
        }
    }

    if (modifiers) *modifiers = mods;
    if (keycodes) memcpy(keycodes, keys, sizeof keys);
}

int usb_keyboard_input_hotkey_held(uint8_t usage) {
    if (!picom8_hotkey_usage(usage)) return 0;
    uint8_t keys[6];
    usb_keyboard_input_get_report(NULL, keys);
    for (unsigned i = 0; i < sizeof keys; ++i)
        if (keys[i] == usage) return 1;
    return 0;
}

int usb_keyboard_input_usage_held(uint8_t usage) {
    int held = 0;
    if (report_lock_ready) critical_section_enter_blocking(&report_lock);
    for (unsigned i = 0; i < sizeof report_keycodes; ++i) {
        if (report_keycodes[i] == usage) { held = 1; break; }
    }
    if (report_lock_ready) critical_section_exit(&report_lock);
    return held;
}

int usb_keyboard_input_key_count(void) {
    int count = 0;
    if (report_lock_ready) critical_section_enter_blocking(&report_lock);
    for (unsigned i = 0; i < sizeof report_keycodes; ++i)
        if (report_keycodes[i]) ++count;
    if (report_lock_ready) critical_section_exit(&report_lock);
    return count;
}
