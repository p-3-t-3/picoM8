// =====================================================================
// menu.h — sdílené menu picoM8 na VGA.
// ---------------------------------------------------------------------
// Všechno tady běží na Core 1 a kreslí přímo do framebufferu. Stroje
// nekreslí vlastní obrazovky: dodají položky (machine_menu_t v
// core/machine.h) a seznamy přes menu_select_list(). Vzhled, ovládání
// a zkratky jsou tak pro všechny stroje stejné:
//
//   Šipky nahoru/dolů   pohyb
//   Enter / šipka vpravo  potvrzení
//   Esc                 zpět
// =====================================================================
#ifndef PICOM8_MENU_H
#define PICOM8_MENU_H

#include <stddef.h>
#include "../core/machine.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MENU_NONE (-1)

#define MENU_FLAG_CANCEL    0x01u   // Esc vrátí MENU_NONE
#define MENU_FLAG_AUTOBOOT  0x02u   // po 10 s bez klávesy vrátí výchozí volbu

// Text jednoho řádku seznamu; line má vždy aspoň 44 bajtů.
typedef void (*menu_row_fn)(int index, char *line, size_t line_size,
                            void *ctx);

typedef enum {
    MENU_EXIT_RESUME = 0,           // pokračovat v emulaci
    MENU_EXIT_RESET,                // machine reset, not power-on RAM initialization
    MENU_EXIT_RESTART,              // restartovat Pico a vybrat jiný stroj
    MENU_EXIT_NMI                   // request NMI on the emulation core, then resume
} menu_exit_t;

// Úvodní animace; klávesa ji přeskočí.
void menu_boot_logo(void);

// Výběr stroje ze seznamu machine_list[]. Vrátí jeho index.
int menu_select_machine(int default_index);

// Řádek pod nadpisem menu (typicky jméno stroje).
void menu_set_subtitle(const char *text);

// Lists and runtime menus share compact rows and a scrolling viewport.
// Obecný seznam. unit je krátké označení do patičky ("ROM", "TAP").
// Vrátí vybraný index, nebo MENU_NONE po Esc s MENU_FLAG_CANCEL.
int menu_select_list(const char *title, const char *unit, int count,
                     int selected, menu_row_fn row, void *ctx,
                     unsigned flags);

// Zpráva, čeká na Enter nebo Esc.
void menu_message(const char *headline, const char *detail);

// Totéž, ale bez čekání: pro průběh dlouhé operace (zápis do flash).
void menu_notice(const char *headline, const char *detail);

// Měření rychlosti emulace z hlavní smyčky Core 0 (platform/rp2040_main).
// fps je desetinásobek snímků za sekundu, load kolik procent rozpočtu
// snímku emulace spotřebuje. Menu je ukazuje v patičce.
uint32_t picom8_perf_fps_x10(void);
uint32_t picom8_perf_load_percent(void);

// Runtime menu (Scroll Lock): položky stroje a pod nimi společné položky.
menu_exit_t menu_run_machine(const machine_iface_t *machine);

// LED status strip mode chosen in the runtime menu (LED_STRIP_* from
// tape_overlay.h); lasts for the session like Scanlines.
int menu_led_mode(void);

#ifdef __cplusplus
}
#endif

#endif
