// =====================================================================
// hid_keys.h — HID usage kódy a klávesové zkratky emulátoru.
// ---------------------------------------------------------------------
// Shared emulator keys. Scroll Lock is reserved for the menu; Esc and
// F1–F12 remain machine keys (PMD 85 uses F1–F12 as K0–K11).
//
//   Scroll Lock menu emulátoru (bez modifikátoru)
// Reset is available in the menu; Ondra also has a menu NMI action.
//
// The machine never sees Scroll Lock, even with modifiers held.
// All other keys and modifiers are passed through unchanged.
// =====================================================================
#ifndef PICOM8_HID_KEYS_H
#define PICOM8_HID_KEYS_H

#include <stdint.h>

#define HID_MOD_LCTRL   0x01
#define HID_MOD_LSHIFT  0x02
#define HID_MOD_LALT    0x04
#define HID_MOD_RCTRL   0x10
#define HID_MOD_RSHIFT  0x20
#define HID_MOD_RALT    0x40
#define HID_MOD_CTRL    (HID_MOD_LCTRL | HID_MOD_RCTRL)

#define HID_ENTER       0x28
#define HID_ESC         0x29
#define HID_F5          0x3E
#define HID_F6          0x3F
#define HID_F7          0x40
#define HID_F8          0x41
#define HID_SCROLL_LOCK 0x47
#define HID_RIGHT       0x4F
#define HID_LEFT        0x50
#define HID_DOWN        0x51
#define HID_UP          0x52
#define HID_KP_ENTER    0x58

#define PICOM8_HOTKEY_MENU   HID_SCROLL_LOCK

static inline int picom8_hotkey_usage(uint8_t usage) {
    return usage == PICOM8_HOTKEY_MENU;
}

#endif
