// z80.h — veřejné API C portu Z80 jádra (z DrGoldfire Z80.js).
#ifndef Z80_H
#define Z80_H

#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int a, b, c, d, e, h, l, f;
    int a_prime, b_prime, c_prime, d_prime, e_prime, h_prime, l_prime, f_prime;
    int ix, iy, i, r, sp, pc;
    int imode, iff1, iff2, halted;
} z80_state_t;

typedef struct {
    z80_state_t registers;
    int delayed_di, delayed_ei, cycle_counter;
} z80_snapshot_state_t;

typedef struct {
    uint32_t instructions;
    uint32_t cb_prefixes;
    uint32_t ed_prefixes;
    uint32_t dd_prefixes;
    uint32_t fd_prefixes;
    uint32_t halt_ticks;
} z80_frame_stats_t;

typedef int (*z80_fast_io_write_t)(uint16_t port, uint8_t value);

// Inicializace: předej core callbacky (paměť + I/O).
void z80_init(uint8_t (*mem_read)(uint16_t),
              void    (*mem_write)(uint16_t, uint8_t),
              uint8_t (*io_read)(uint16_t),
              void    (*io_write)(uint16_t, uint8_t));
void z80_set_fast_io_write(z80_fast_io_write_t fast_write);

void z80_reset(void);
int  z80_run_instruction(void);          // vrací počet T-taktů
void z80_interrupt(int non_maskable, int data);

int  z80_get_pc(void);
int  z80_get_iff1(void);
int  z80_pending_delayed_ei(void);
void z80_take_frame_stats(z80_frame_stats_t *s);
#if PICOM8_Z80_OPCODE_HISTOGRAM
void z80_take_opcode_histogram(uint32_t counts[256]);
void z80_take_prefix_histogram(uint8_t prefix, uint32_t counts[256]);
#endif

void z80_get_state(z80_state_t *s);
void z80_set_state(const z80_state_t *s);
void z80_get_snapshot_state(z80_snapshot_state_t *s);
void z80_set_snapshot_state(const z80_snapshot_state_t *s);

#ifdef __cplusplus
}
#endif
#endif
