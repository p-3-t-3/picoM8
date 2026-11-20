// =====================================================================
// hot_sections.h — horký kód picoM8 v RAM, ne ve flash.
// ---------------------------------------------------------------------
// Na RP2040 se kód z flash čte přes XIP cache a každý výpadek je stall.
// Jádra procesorů a videoprocesor proto běží ze SRAM. Z80 má svůj
// core/picom8_sections.h, zbytek picoM8 používá tohle.
//
// Cena je RAM (pár kilobajtů na modul), zisk ukazuje zátěž v patičce
// menu emulátoru.
// =====================================================================
#ifndef PICOM8_HOT_SECTIONS_H
#define PICOM8_HOT_SECTIONS_H

#ifndef PICOM8_RUN_HOT_FROM_RAM
#if defined(PICOM8_HOST_BUILD)
#define PICOM8_RUN_HOT_FROM_RAM 0
#else
#define PICOM8_RUN_HOT_FROM_RAM 1
#endif
#endif

#if PICOM8_RUN_HOT_FROM_RAM
#include "pico.h"
#define PICOM8_HOT_FUNC(name) __time_critical_func(name)
#define PICOM8_HOT_DATA __not_in_flash("picom8_hot")
#else
#define PICOM8_HOT_FUNC(name) name
#define PICOM8_HOT_DATA
#endif

// Code and tables used only by 8080 machines (PMD 85, SAPI-1). On the Pico
// they live in a CPU overlay at the top of SRAM: platform/cpu_overlay.c copies
// them there only when an 8080 machine boots, and a Z80 machine gets that
// SRAM as heap instead. Nothing here may run before the machine is chosen.
#if PICOM8_RUN_HOT_FROM_RAM
#define PICOM8_I8080_FUNC(name) \
    __attribute__((section(".picom8_i8080.text." #name))) name
#define PICOM8_I8080_DATA __attribute__((section(".picom8_i8080.rodata")))
#else
#define PICOM8_I8080_FUNC(name) name
#define PICOM8_I8080_DATA
#endif

#endif
