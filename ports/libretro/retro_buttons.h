// =====================================================================
// retro_buttons.h — tlačítka handheldu -> klávesy stroje.
// ---------------------------------------------------------------------
// Společné pro všechny stroje picoM8 v libretru:
//
//   - volby jádra „D-pad“ a „Tlačítko A … Start“ (výchozí stav),
//   - soubor <hra>.keys vedle hry, který má přednost (přežije novou
//     verzi jádra),
//   - stránka „Tlačítka pro tuto hru“ v menu jádra,
//   - převod stavu gamepadu na HID report (retro_keyboard.c), ze kterého
//     klávesová mapa stroje skládá matici — stejně jako z USB klávesnice.
//
// Stroj dodá jen tabulku kláves (HID kód + modifikátory) a výchozí
// přiřazení. D-pad je pro všechny stroje stejný: joystick = numerická
// klávesnice 8/2/4/6, kurzory = šipky. Tak to mají klávesové mapy Ondry
// i SORDu na desce picoM8.
// =====================================================================
#ifndef PICOM8_RETRO_BUTTONS_H
#define PICOM8_RETRO_BUTTONS_H

#include <stddef.h>
#include <stdint.h>
#include "libretro.h"
#include "retro_menu.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RB_BUTTONS 9            // A B X Y L1 R1 L2 R2 Start
#define RB_OPTION_COUNT (RB_BUTTONS + 1)    // + D-pad

typedef struct {
    const char *value;          // hodnota volby i v souboru .keys
    const char *label;          // co vidí uživatel
    uint8_t usage;              // HID kód, 0 = žádný
    uint8_t mods;               // HID modifikátory
} rb_key_t;

typedef struct {
    const char *prefix;         // klíče voleb: <prefix>_dpad, <prefix>_btn_x
    const char *title;          // hlavička souboru .keys, např. "Ondra"
    const char *info;           // popis voleb tlačítek
    const rb_key_t *keys;       // [0] musí být "none"
    int key_count;
    const char *defaults[RB_BUTTONS];   // hodnoty z keys[] (A..Start)
    // Výchozí D-pad: "both", "joystick" nebo "cursors". NULL = "both".
    // SORD M5 chce "joystick": jeho kurzory jsou CTRL + znak a hry
    // čtou CTRL jako akci.
    const char *dpad_default;
} rb_config_t;

void rb_init(const rb_config_t *cfg);

// Doplní definice voleb (D-pad + tlačítka) od pozice defs[0]; vrací počet.
int  rb_fill_options(struct retro_core_option_definition *defs, int max);
void rb_apply_options(retro_environment_t env);

const struct retro_input_descriptor *rb_descriptors(void);

// Každý snímek: gamepad -> HID report.
void rb_map_pad(retro_input_state_t in);

// Po nahrání hry (NULL = bez hry): načte <hra>.keys.
void rb_content_loaded(const char *path);
int  rb_has_game(void);

// Stránka v menu.
extern const rmenu_page_t rb_page;
void rb_page_begin(void);
int  rb_page_save(char *msg, size_t msg_size);
const char *rb_game_name(void);         // jméno hry pro podtitulek

#ifdef __cplusplus
}
#endif

#endif
