// =====================================================================
// retro_keyboard.h — HID report složený z libretro vstupů.
// ---------------------------------------------------------------------
// Stroje picoM8 čtou klávesnici jako USB HID boot report (modifikátory
// + 6 kódů kláves) přes usb_keyboard_input_get_machine_report(). Tady
// ten report skládáme ze dvou zdrojů:
//
//   1. gamepad — stroj si sám řekne, kterým HID kódům odpovídá D-pad
//      a tlačítka (Ondra: numerický blok = joystick, šipky = kurzory),
//   2. USB klávesnice připojená k handheldu (RETRO_DEVICE_KEYBOARD).
//
// Klávesové mapy strojů (machines/<stroj>/<stroj>_keyboard.c) tak
// zůstávají beze změny — vidí stejný report jako na desce picoM8.
// =====================================================================
#ifndef PICOM8_RETRO_KEYBOARD_H
#define PICOM8_RETRO_KEYBOARD_H

#include <stdint.h>
#include "libretro.h"

#ifdef __cplusplus
extern "C" {
#endif

void retro_kbd_begin(void);                     // prázdný report
void retro_kbd_add_usage(uint8_t usage);        // gamepad nebo klávesa
void retro_kbd_add_modifiers(uint8_t mods);
void retro_kbd_poll_keyboard(retro_input_state_t input_state);

#ifdef __cplusplus
}
#endif

#endif
