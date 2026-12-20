// i8080.h - public API for the Intel 8080 core.
#ifndef PICOM8_I8080_H
#define PICOM8_I8080_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t pc, sp;
    uint8_t a, f, b, c, d, e, h, l;
    uint8_t inte;
    uint8_t halted;
    uint8_t ei_delay;
    int pending_irq_vector;
    uint64_t cycles;
} i8080_state_t;

void i8080_init(uint8_t (*mem_read)(uint16_t),
                void    (*mem_write)(uint16_t, uint8_t),
                uint8_t (*io_read)(uint16_t),
                void    (*io_write)(uint16_t, uint8_t));
void i8080_reset(void);
int  i8080_step(void);
void i8080_interrupt(int data);
/* Called only when INTE permits acceptance. Return a RST opcode, or -1.
 * The callback may acknowledge a board's interrupt controller here. */
void i8080_set_interrupt_ack(int (*acknowledge)(void));

/* Machines whose bus stretches CPU cycles (Mato's video brake) pass a table
 * of 512 bytes: entry op is the instruction, entry 256 + op the same
 * instruction when a conditional CALL/RET is taken. The low nibble applies
 * when the instruction starts on an even T-state, the high nibble on an odd
 * one; the core adds nibble - 1 T-states. NULL adds nothing;
 * i8080_init() clears the table, reset keeps it. */
void i8080_set_cycle_adjust(const uint8_t *table);
uint16_t i8080_pc(void);

void i8080_get_state(i8080_state_t *s);
void i8080_set_state(const i8080_state_t *s);

#ifdef __cplusplus
}
#endif

#endif
