// Sdílená schránka na HID report mezi USB hostem (Core 1) a strojem (Core 0).
#ifndef USB_KEYBOARD_INPUT_H
#define USB_KEYBOARD_INPUT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void usb_keyboard_input_init(void);
void usb_keyboard_input_set_report(uint8_t modifiers, const uint8_t keycodes[6]);
void usb_keyboard_input_clear_report(void);
// Vyzvedne poslední report tak, jak přišel z klávesnice.
void usb_keyboard_input_get_report(uint8_t *modifiers, uint8_t keycodes[6]);
// Machine report: only Scroll Lock is removed; all other keys and
// modifiers are passed through unchanged.
void usb_keyboard_input_get_machine_report(uint8_t *modifiers,
                                           uint8_t keycodes[6]);
// Is the modifier-free emulator menu key held?
int usb_keyboard_input_hotkey_held(uint8_t usage);
int usb_keyboard_input_usage_held(uint8_t usage);
int usb_keyboard_input_key_count(void);

#ifdef __cplusplus
}
#endif

#endif
