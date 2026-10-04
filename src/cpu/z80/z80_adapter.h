// Z80 adapter for the cpu.h contract. Inline wrappers call the shared
// Z80 core and bind the machine's memory/I/O callbacks.
#ifndef PICOM8_Z80_ADAPTER_H
#define PICOM8_Z80_ADAPTER_H

#ifdef PICOM8_CPU_NAME
#error "V jedné překladové jednotce smí být jen jeden procesor"
#endif

#include "../cpu.h"
#include "z80.h"

#define PICOM8_CPU_NAME "Z80"

static inline void cpu_bind_bus(const cpu_bus_t *bus) {
    z80_init(bus->mem_read, bus->mem_write, bus->io_read, bus->io_write);
}

static inline void cpu_reset(void) { z80_reset(); }

static inline int cpu_step(void) { return z80_run_instruction(); }

static inline void cpu_interrupt(int non_maskable, int data) {
    z80_interrupt(non_maskable, data);
}

static inline void cpu_get_common_state(cpu_common_state_t *s) {
    z80_state_t z;
    z80_get_state(&z);
    s->pc = (uint16_t)z.pc;
    s->sp = (uint16_t)z.sp;
    s->a = (uint8_t)z.a;
    s->f = (uint8_t)z.f;
    s->b = (uint8_t)z.b;
    s->c = (uint8_t)z.c;
    s->d = (uint8_t)z.d;
    s->e = (uint8_t)z.e;
    s->h = (uint8_t)z.h;
    s->l = (uint8_t)z.l;
    s->halted = (uint8_t)z.halted;
}

#endif
