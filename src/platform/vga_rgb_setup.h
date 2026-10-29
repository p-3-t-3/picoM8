#ifndef PICOM8_VGA_RGB_SETUP_H
#define PICOM8_VGA_RGB_SETUP_H

#include "hardware/pio.h"

// Called only with the RGB SM and its DMA stopped. Keep this sequence shared
// with the host test so FIFO/autopull behavior is checked during register load.
static inline void vga_prime_rgb_registers(PIO pio, unsigned sm,
                                           unsigned program_offset,
                                           uint32_t delay_loops,
                                           uint32_t width) {
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(program_offset));
    pio_sm_put_blocking(pio, sm, delay_loops - 1u);
    pio_sm_exec(pio, sm, pio_encode_pull(false, true));
    // Consume this word. MOV would leave OSR full, making the next PULL
    // a no-op under autopull and loading the delay count as the line width.
    pio_sm_exec(pio, sm, pio_encode_out(pio_isr, 32));
    pio_sm_put_blocking(pio, sm, width - 1u);
    pio_sm_exec(pio, sm, pio_encode_pull(false, true));
    pio_sm_exec(pio, sm, pio_encode_out(pio_y, 32));
}

#endif
