// pico/critical_section.h for Circle.
//
// Same semantics as the Pico SDK: IRQs off on the calling core plus a
// spin lock against the other cores. Backed by Circle's CSpinLock at
// IRQ_LEVEL (src/compat_pico.cpp).
#ifndef RASPIM8_COMPAT_CRITICAL_SECTION_H
#define RASPIM8_COMPAT_CRITICAL_SECTION_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { void *lock; } critical_section_t;

void critical_section_init(critical_section_t *cs);
void critical_section_enter_blocking(critical_section_t *cs);
void critical_section_exit(critical_section_t *cs);

#ifdef __cplusplus
}
#endif

#endif
