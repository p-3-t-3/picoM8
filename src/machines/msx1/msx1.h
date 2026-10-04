// =====================================================================
// msx1.h — MSX1 (evropský, PAL) v picoM8.
// ---------------------------------------------------------------------
// Z80,
// TMS9918A jako sdílená periferie, 8255 pro sloty a klávesnici, 64 kB
// RAM ze sdílené `machine_ram`.
//
// Slots: 32 kB BIOS (built-in C-BIOS or an SD image) in primary slot 0,
// cartridge in slot 1, RAM in slot 3/subslot 2. BASIC availability
// depends on the selected BIOS.
//
// I/O: 98/99 VDP, A0-A2 AY-3-8910, A8-AB 8255.
// VDP INT je na MSX drátovaný rovnou na INT procesoru, žádné CTC.
// =====================================================================
#ifndef PICOM8_MSX1_H
#define PICOM8_MSX1_H

#include <stdint.h>
#include "../../core/machine.h"
#include "../../devices/tms9918.h"

#define MSX1_CPU_HZ     3579545u
#define MSX1_FPS        50
#define MSX1_BIOS_SIZE  0x8000u
#define MSX1_KEY_ROWS   11

#ifdef __cplusplus
extern "C" {
#endif

// --- sběrnice a běh (msx1_bus.c, Core 0) ---
void msx1_bus_init(void);
void msx1_bus_reset(int cold);
int  msx1_run_frame(void);
tms9918_t *msx1_vdp(void);
int  msx1_alloc_vdp(void);              // Core 1, po výběru stroje

// --- klávesnice (msx1_keyboard.c, Core 0) ---
void msx1_keyboard_update(void);
void msx1_keyboard_reset(void);
uint8_t msx1_keyboard_row(int row);     // aktivní v nule

// --- start a menu (msx1_menu.c, Core 1) ---
extern const machine_menu_t msx1_menu;
int msx1_menu_prepare(void);
// Only before boot: release the VDP when startup selection is cancelled.
void msx1_release_vdp(void);

// Vestavěný BIOS ve flash: C-BIOS (rom_cbios_msx1.c). Původní MSX BIOS se
// šířit nesmí, takže tohle je jediný BIOS v repozitáři; cartridge na něm
// běží, MSX BASIC v něm ale není. Viz docs/roms.md.
extern const uint8_t msx1_cbios[];
extern const int msx1_cbios_len;

// Vyměnit BIOS za jiný obraz 32 kB (NULL = zpátky C-BIOS). Platí od
// dalšího resetu stroje.
void msx1_bus_set_bios(const uint8_t *rom);

#ifdef __cplusplus
}
#endif

#endif
