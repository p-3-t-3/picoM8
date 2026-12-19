// =====================================================================
// machine.h — rozhraní jednoho emulovaného stroje.
// ---------------------------------------------------------------------
// Jedna binárka nese všechny stroje. Po úvodní animaci si uživatel
// vybere stroj ze seznamu machine_list[] a teprve ten se spustí; volba
// jiného stroje znamená restart Pica (položka „Restart picoM8“ v menu).
//
// Sdílená smyčka (platform/rp2040_main.cpp) drží časování snímků,
// mezijaderný handshake, klávesové zkratky a obrazovou pipeline. Stroj
// dodá jedinou tabulku; o VGA, USB ani SD vědět nemusí, kromě vlastního
// menu a načítání médií, které jdou přes sdílené platform/menu.h a
// platform/sd_files.h.
//
// Obraz jde přes video_source_t, takže bitmapová Ondra i stroje s VDP
// používají stejnou cestu. Procesor se váže při překladu stroje (viz
// cpu/cpu.h), takže se v téhle tabulce neobjevuje.
//
// Dělba jader:
//   prepare(), menu a draw_overlay() běží na Core 1,
//   boot() a všechno kolem snímku na Core 0.
// =====================================================================
#ifndef PICOM8_MACHINE_H
#define PICOM8_MACHINE_H

#include <stdint.h>
#include "video.h"

#ifdef __cplusplus
extern "C" {
#endif

// Operační paměť sdílená všemi stroji. Běží vždy jen jeden, takže 64 kB
// stačí jednou; na RP2040 je to čtvrtina SRAM. Stroj ji při bootu smaže.
#define MACHINE_RAM_SIZE 0x10000u
extern uint8_t machine_ram[MACHINE_RAM_SIZE];

// --- vlastní položky runtime menu ---------------------------------------
// Sdílené menu (Scroll Lock) zobrazí nejdřív položky stroje a pod ně
// společné položky picoM8 (restart). Detail je text vpravo od popisku.
typedef struct {
    const char *label;
    const char *(*detail)(void);        // smí být NULL
    uint8_t (*swatch)(void);            // barevný vzorek RGB222, smí být NULL
} machine_menu_item_t;

typedef enum {
    MACHINE_MENU_STAY = 0,              // zůstat v menu a překreslit ho
    MACHINE_MENU_RESUME,                // zavřít menu a pokračovat v emulaci
    MACHINE_MENU_NMI,                   // close menu; emulation core requests NMI
    MACHINE_MENU_RESET                  // close menu; emulation core resets the machine
} machine_menu_result_t;

typedef struct {
    const machine_menu_item_t *items;
    int count;
    void (*open)(void);                 // otevření menu, smí být NULL
    machine_menu_result_t (*select)(int index);
    void (*cancel)(void);               // Esc bez uložení, smí být NULL
    // Insert shared controls before these machine-item indices. Zero or an
    // out-of-range index keeps the default placement after machine items.
    int scanlines_before;
    int reset_before;
} machine_menu_t;

/* Render-core query: the name remains valid until the next menu operation.
 * Position is consumed tape data, independent of SD buffering. */
typedef struct {
    const char *name;
    int percent;
} machine_tape_status_t;

/* Indicator LEDs of the emulated machine, shown in the status strip.
 * color is a framebuffer colour (vga_color.h) used while the LED is lit. */
typedef struct {
    const char *label;
    uint8_t color;
} machine_led_t;

#define MACHINE_LED_MAX 8

struct machine_image;                // platform/machine_images.h

typedef struct {
    const char *name;               // "Ondra SPO 186", "PMD 85.1", ...
    const char *cpu_name;           // PICOM8_CPU_NAME z adaptéru procesoru
    int fps;                        // emulovaná snímková frekvence
    uint32_t cpu_hz;                // takt emulovaného procesoru

    const video_source_t *video;

    // --- start ---
    // Core 1, po výběru stroje a před boot(): volby a média, která musí
    // být připravená dřív, než se rozběhne procesor (EPROM, monitor).
    // May draw menus and read SD. Return 1 to boot, 0 to go back to
    // machine selection (before emulation starts). May be NULL.
    int (*prepare)(void);
    // Core 0: bind the CPU bus and initialize the machine's power-on state.
    void (*boot)(void);

    // --- ustálený snímek, Core 0 ---
    void (*read_input)(void);       // navzorkuj klávesnici/joystick do stroje
    int  (*run_frame)(void);        // odemuluj snímek; NEkreslí pixely
    void (*reset)(int power_on);    // nonzero also initializes power-on RAM state

    // --- volitelné, smí být NULL ---
    // Snímková frekvence přepínatelná za běhu (PAL/NTSC). Smí být NULL,
    // pak platí `fps`. Čte ji smyčka Core 0 na každý snímek.
    int  (*fps_now)(void);
    void (*nmi)(void);              // emulation core, after the menu NMI action
    const machine_menu_t *menu;     // Core 1, vlastní položky menu
    void (*draw_overlay)(void);     // Core 1, po vykreslení snímku
    int (*tape_status)(machine_tape_status_t *status); // 0 = no cassette mounted
    // Render core, once per frame: bit i = leds[i] is lit. Reads a latch the
    // emulation core already keeps, so it costs nothing per instruction.
    const machine_led_t *leds;      // NULL = no LEDs
    uint8_t led_count;              // up to MACHINE_LED_MAX
    uint8_t (*led_state)(void);
    const struct machine_image *image;  // picture in the machine menu
} machine_iface_t;

// Seznam strojů, ze kterého se vybírá po úvodní animaci (core/machines.c).
extern const machine_iface_t *const machine_list[];
extern const int machine_count;

#ifdef __cplusplus
}
#endif

#endif
