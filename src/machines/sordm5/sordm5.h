// =====================================================================
// sordm5.h — SORD M5 v picoM8.
// ---------------------------------------------------------------------
// Paměť je sdílená `machine_ram`, obraz jde přes
// TMS9918A jako sdílenou periferii, zvuk přes SN76489 a menu přes
// platform/menu.h.
//
// Mapa paměti: 0000-1FFF monitor ROM, od 2000 cartridge (zaokrouhlená na
// stránky po 2 kB) a nad ní RAM až do FFFF. ROM leží ve flash a čte se
// přes XIP, takže `machine_ram` je celých 64 kB RAM i pod ROM — to je
// příprava na přepínač RAM/ROM, který skutečný stroj s rozšířením umí.
//
// I/O: 00-03 Z80 CTC, 10/11 VDP data/řízení, 20-2F SN76489,
// 30-36 klávesnice (zrcadleno 38-3E), 37 joystick, 50 stav HALT/RESET.
// VDP INT není na procesoru přímo, krmí kanál 3 CTC (CK3 = VDP INT).
// =====================================================================
#ifndef PICOM8_SORDM5_H
#define PICOM8_SORDM5_H

#include <stdint.h>
#include "../../core/machine.h"
#include "../../devices/tms9918.h"
#include "../../devices/z80ctc.h"

#define SORDM5_CPU_HZ       3579545u
// SN76489AN runs from the same 14.31818 MHz / 4 clock as the CPU.
#define SORDM5_PSG_HZ       SORDM5_CPU_HZ
// Evropský (PAL) M5 má TMS9929A a snímkovou frekvenci 50 Hz, stejně jako
// Ondra a PMD 85. Japonský NTSC kus s TMS9918A jede na 60 Hz; BASIC měří
// čas počítáním snímků, takže na PAL stroji jdou jeho hodiny o pětinu
// pomaleji — starší implementace to obcházela emulací 59 Hz.
#define SORDM5_FPS          50      // výchozí PAL
#define SORDM5_FPS_NTSC     60
#define SORDM5_MONITOR_SIZE 0x2000u
#define SORDM5_CART_BASE    0x2000u
#define SORDM5_CART_MAX     (0x10000u - SORDM5_CART_BASE)
#define SORDM5_KEY_ROWS     7

#ifdef __cplusplus
extern "C" {
#endif

// --- sběrnice a běh (sordm5_bus.c, Core 0) ---
int  sordm5_alloc_vdp(void);            // Core 1: alokace TMS9918 po výběru
void sordm5_release_vdp(void);
void sordm5_bus_init(void);

// Monitor i cartridge jsou ve flash a sběrnice je čte přes XIP, stejně
// jako BIOS a cartridge u MSX1. machine_ram je proto celých 64 kB RAM —
// bez toho by nešel udělat přepínač RAM/ROM (u Ondry mp1_enabled).
// NULL = vestavěný obraz.
void sordm5_mount_monitor(const uint8_t *rom);
void sordm5_mount_cart(const uint8_t *rom, uint32_t len);
void sordm5_mount_builtin_cart(void);
void sordm5_bus_reset(int clear_ram);
int  sordm5_run_frame(void);

// PAL 50 Hz / NTSC 60 Hz. Video je u PAL kusu 50 Hz, ale BASIC měří čas
// počítáním snímků a jeho ROM počítá s 60 Hz, takže na NTSC jdou jeho
// hodiny správně. Přepíná se v menu, mění i takty na snímek.
int  sordm5_fps(void);
void sordm5_fps_toggle(void);
const char *sordm5_fps_name(void);
tms9918_t *sordm5_vdp(void);
z80ctc_t  *sordm5_ctc(void);            // stav CTC pro uložené pozice
uint32_t sordm5_take_irq_count(void);   // přerušení od minulého dotazu


// --- klávesnice a joystick (sordm5_keyboard.c, Core 0) ---
void sordm5_keyboard_update(void);
void sordm5_keyboard_reset(void);
uint8_t sordm5_keyboard_row(int row);       // aktivní v jedničce
uint8_t sordm5_joystick(void);

// --- start a menu (sordm5_menu.c, Core 1) ---
extern const machine_menu_t sordm5_menu;
int sordm5_menu_prepare(void);

// Vestavěný monitor (rom_sord_monitor.c) a cartridge BASIC-F
// (rom_sord_basic.c) — holý M5 bez cartridge je v reálu němý stroj.
extern const uint8_t sord_monitor_rom[];
extern const int sord_monitor_rom_len;
extern const uint8_t sord_cart_basic[];
extern const int sord_cart_basic_len;

#ifdef __cplusplus
}
#endif

#endif
