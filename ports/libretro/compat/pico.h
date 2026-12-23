// =====================================================================
// compat/pico.h — náhrada Pico SDK hlavičky pro libretro build.
// ---------------------------------------------------------------------
// Jádra picoM8 includují "pico.h" jen kvůli umístění horkého kódu do
// SRAM (__time_critical_func, __not_in_flash). Na Linuxu žádná XIP flash
// není, takže obě makra jsou prázdná a kód zůstává beze změny.
// =====================================================================
#ifndef PICOM8_COMPAT_PICO_H
#define PICOM8_COMPAT_PICO_H

#define __time_critical_func(name) name
#define __not_in_flash(section)
#define __not_in_flash_func(name) name

#endif
