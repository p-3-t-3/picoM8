// Intel 8080 pod kontraktem cpu.h, jako tenká inline vrstva nad jádrem.
#ifndef PICOM8_I8080_ADAPTER_H
#define PICOM8_I8080_ADAPTER_H

#ifdef PICOM8_CPU_NAME
#error "V jedné překladové jednotce smí být jen jeden procesor"
#endif

#include "../cpu.h"
#include "i8080.h"

#define PICOM8_CPU_NAME "i8080"

static inline void cpu_bind_bus(const cpu_bus_t *bus) {
    i8080_init(bus->mem_read, bus->mem_write, bus->io_read, bus->io_write);
}

static inline void cpu_reset(void) { i8080_reset(); }

static inline int cpu_step(void) { return i8080_step(); }

static inline void cpu_interrupt(int non_maskable, int data) {
    (void)non_maskable;
    i8080_interrupt(data);
}

static inline void cpu_get_common_state(cpu_common_state_t *s) {
    i8080_state_t i;
    i8080_get_state(&i);
    s->pc = i.pc;
    s->sp = i.sp;
    s->a = i.a;
    s->f = i.f;
    s->b = i.b;
    s->c = i.c;
    s->d = i.d;
    s->e = i.e;
    s->h = i.h;
    s->l = i.l;
    s->halted = i.halted;
}

#endif
