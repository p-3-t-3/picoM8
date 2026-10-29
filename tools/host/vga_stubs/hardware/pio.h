#ifndef VGA_TEST_PIO_H
#define VGA_TEST_PIO_H

#include <stdbool.h>
#include <stdint.h>
typedef struct pio_model *PIO;
enum pio_src_dest { pio_pins = 0, pio_x = 1, pio_y = 2,
                   pio_null = 3, pio_isr = 6, pio_osr = 7 };
static inline unsigned pio_encode_jmp(unsigned address) { return address & 31u; }
static inline unsigned pio_encode_pull(bool if_empty, bool block) {
    return 0x8080u | (if_empty ? 0x40u : 0) | (block ? 0x20u : 0);
}
static inline unsigned pio_encode_mov(enum pio_src_dest dest, enum pio_src_dest src) {
    return 0xa000u | (dest << 5) | src;
}
static inline unsigned pio_encode_out(enum pio_src_dest dest, unsigned count) {
    return 0x6000u | (dest << 5) | (count & 31u);
}
void pio_sm_clear_fifos(PIO pio, unsigned sm);
void pio_sm_restart(PIO pio, unsigned sm);
void pio_sm_exec(PIO pio, unsigned sm, unsigned instruction);
void pio_sm_put_blocking(PIO pio, unsigned sm, uint32_t value);

#endif
