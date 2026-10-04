// =====================================================================
// matrix_keyboard.h — maticová klávesnice desky jako zdroj HID reportů
// ---------------------------------------------------------------------
// Deska PicoMputer (MCUME `PICOMPUTER` + `USE_VGA`) nemá USB konektor pro
// klávesnici, ale 36 tlačítek v matici 6x6. Scanner z nich skládá stejný
// HID report jako USB host, takže stroje, menu i zkratky fungují bez
// jakékoli změny — překlad na matici stroje dělá dál sám stroj.
//
// Zapojení (přebráno z MCUME_pico/config/iopins.h, varianta
// PICOMPUTER + USE_VGA):
//   sloupce (výstup, spíná se do nuly) GP20, GP21, GP22, GP26, GP27, GP28
//   řádky   (vstup s pull-upem)        GP15, GP17, GP14, GP16, GP18, GP19
// Pořadí řádků není podle čísel pinů — kopíruje bitové pořadí, ve kterém
// MCUME matici čte, takže se dají přebírat i jeho tabulky kláves.
//
// Klávesnice nemá číslice, F-klávesy, Esc ani Ctrl. Jsou proto tři
// vrstvy, jako v MCUME:
//   základní            písmena, tečka, Enter, Backspace, mezera, kurzory
//   FN (drží se ALT)    číslice a symboly
//   F (přepne ALT)      F1–F12, Esc, Tab, ';', '='; M emits Scroll Lock
//                       for the menu without SHIFT. SHIFT acts as Ctrl
//                       for machine input. LED on GP25 marks this layer.
// Dlouhý stisk ALT bez jiné klávesy vrstvu F zapne a vypne.
// =====================================================================
#ifndef PICOM8_MATRIX_KEYBOARD_H
#define PICOM8_MATRIX_KEYBOARD_H

#ifdef __cplusplus
extern "C" {
#endif

void matrix_keyboard_init(void);

// Jeden průchod maticí. Sama si drží periodu, takže se smí volat z každé
// otáčky smyčky Core 1.
void matrix_keyboard_task(void);

#ifdef __cplusplus
}
#endif

#endif
