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

#endif
