// picom8_sections.h — volitelne umisteni kritickych casti emulatoru.
#ifndef PICOM8_SECTIONS_H
#define PICOM8_SECTIONS_H

#include "pico.h"

#ifndef PICOM8_Z80_RUN_FROM_RAM
#define PICOM8_Z80_RUN_FROM_RAM 1
#endif

#if PICOM8_Z80_RUN_FROM_RAM
#define PICOM8_Z80_FUNC(name) __time_critical_func(name)
#define PICOM8_Z80_DATA __not_in_flash("picom8_z80")
#else
#define PICOM8_Z80_FUNC(name) name
#define PICOM8_Z80_DATA
#endif

#endif
