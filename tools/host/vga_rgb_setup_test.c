#include "vga_rgb_setup.h"
#include "vga_timing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// RP2040 datasheet sections 3.2.3.3 / 3.5.4.2: restart empties the OSR;
// with autopull enabled, PULL does nothing if OSR is already full. MOV
// copies OSR without consuming it; OUT consumes bits and advances its count.
struct pio_model {
    uint32_t fifo[8], osr, isr, y, pins;
    unsigned count, shifted, pc, clears, restarts;
    bool eager;
};

static void pull(PIO pio) {
    assert(pio->count); // A real empty blocking PULL/OUT would stall here.
    pio->osr = pio->fifo[0];
    --pio->count;
    memmove(pio->fifo, pio->fifo + 1, pio->count * sizeof pio->fifo[0]);
    pio->shifted = 0;
}
static void refill(PIO pio) {
    if (pio->eager && pio->shifted >= 32 && pio->count) pull(pio);
}
void pio_sm_clear_fifos(PIO pio, unsigned sm) {
    assert(sm == 2); pio->count = 0; ++pio->clears;
}
void pio_sm_restart(PIO pio, unsigned sm) {
    assert(sm == 2);
    pio->isr = 0;
    pio->shifted = 32; // OSR bits are retained, but marked exhausted.
    ++pio->restarts;
}
void pio_sm_put_blocking(PIO pio, unsigned sm, uint32_t value) {
    assert(sm == 2 && pio->count < 8);
    pio->fifo[pio->count++] = value;
    refill(pio); // Also exercise refill before the explicit PULL barrier.
}
void pio_sm_exec(PIO pio, unsigned sm, unsigned instruction) {
    assert(sm == 2);
    unsigned dest = (instruction >> 5) & 7u;
    switch (instruction >> 13) {
    case 0:
        assert(dest == 0); pio->pc = instruction & 31u; break;
    case 3: {
        if (pio->shifted >= 32) pull(pio);
        unsigned bits = instruction & 31u;
        if (!bits) bits = 32;
        uint32_t value = pio->osr;
        if (bits < 32) value &= (1u << bits) - 1u;
        if (dest == pio_isr) pio->isr = value;
        else if (dest == pio_y) pio->y = value;
        else if (dest == pio_pins) pio->pins = value;
        else assert(dest == pio_null);
        pio->osr = bits == 32 ? 0 : pio->osr >> bits;
        pio->shifted += bits;
        if (pio->shifted > 32) pio->shifted = 32;
        break;
    }
    case 4: // Autopull makes even unconditional PULL a barrier while full.
        assert((instruction & 0x80u) && (instruction & 0x20u));
        if (pio->shifted >= 32) pull(pio);
        break;
    case 5:
        assert(dest == pio_isr && (instruction & 7u) == pio_osr);
        pio->isr = pio->osr;
        break;
    default: assert(!"Unexpected setup instruction");
    }
    refill(pio);
}

static void check_setup(unsigned width, unsigned scale, unsigned colour_bits, bool eager) {
    // Dirty state represents reopening a menu, changing zoom, resyncing,
    // or resuming the RGB SM after a flash write.
    struct pio_model model = { .osr = 0xdeadbeef, .isr = 0xbad,
                               .y = 8, .count = 8, .eager = eager };
    unsigned loops = vga_rgb_delay_loops(width, scale);
    for (unsigned repeat = 0; repeat < 4; ++repeat) {
        vga_prime_rgb_registers(&model, 2, 2, loops, width);
        assert(model.pc == 2 && model.isr == loops - 1);
        assert(model.y == width - 1); // Old setup loaded loops-1 into Y.
        assert(model.count == 0 && model.shifted == 32);
        assert(model.clears == repeat + 1 && model.restarts == repeat + 1);

        // Check the entire first DMA line, including byte order, padding,
        // source width and absence of a leaked setup word in pixel data.
        unsigned seen = 0;
        for (unsigned word = 0; word < width / 4; ++word) {
            uint32_t data = 0;
            for (unsigned byte = 0; byte < 4; ++byte)
                data |= ((word * 4u + byte + 37u) & 255u) << (byte * 8u);
            pio_sm_put_blocking(&model, 2, data);
            for (unsigned byte = 0; byte < 4; ++byte) {
                pio_sm_exec(&model, 2, pio_encode_out(pio_pins, colour_bits));
                assert(model.pins == ((seen + 37u) & ((1u << colour_bits) - 1u)));
                if (colour_bits == 6)
                    pio_sm_exec(&model, 2, pio_encode_out(pio_null, 2));
                ++seen;
            }
        }
        assert(seen == width && model.count == 0 && model.shifted == 32);
    }
}

int main(void) {
    for (unsigned eager = 0; eager < 2; ++eager) {
        check_setup(320, 3, 6, eager);
        check_setup(256, 4, 6, eager);
        check_setup(320, 3, 8, eager);
        check_setup(256, 4, 8, eager);
        check_setup(256, 3, 6, eager);
    }
    puts("PASS: real RGB setup preserves line width, consumes both control words, and streams full RGB222/RGB332 DMA lines after restart");
}
