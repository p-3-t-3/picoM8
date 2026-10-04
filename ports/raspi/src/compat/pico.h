// pico.h for Circle. picoM8 places its hot code in RP2040 SRAM with these
// macros; on the Pi everything already runs from cached SDRAM, so they
// expand to nothing (same as picoM8's host build).
#ifndef RASPIM8_COMPAT_PICO_H
#define RASPIM8_COMPAT_PICO_H

#define __time_critical_func(x) x
#define __not_in_flash(group)
#define __not_in_flash_func(x) x

#endif
