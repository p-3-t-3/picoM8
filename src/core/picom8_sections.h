// picom8_sections.h — volitelne umisteni kritickych casti emulatoru.
#ifndef PICOM8_SECTIONS_H
#define PICOM8_SECTIONS_H

#include "pico.h"

#ifndef PICOM8_Z80_RUN_FROM_RAM
#define PICOM8_Z80_RUN_FROM_RAM 1
#endif

// Z80-only code and tables form a CPU overlay at the top of SRAM, loaded by
// platform/cpu_overlay.c only when a Z80 machine boots (see hot_sections.h).
#if PICOM8_Z80_RUN_FROM_RAM && !defined(PICOM8_HOST_BUILD)
#define PICOM8_Z80_FUNC(name) \
    __attribute__((section(".picom8_z80.text." #name))) name
#define PICOM8_Z80_DATA __attribute__((section(".picom8_z80.rodata")))
#else
#define PICOM8_Z80_FUNC(name) name
#define PICOM8_Z80_DATA
#endif

#endif
