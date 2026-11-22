// Execute the generated PIO instruction words with synchronous SM clocks.
// This checks the actual assembled timing, not another copy of the modeline.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vga_timing.h"
#define PICO_NO_HARDWARE 1
#include "vga.pio.h"

typedef struct {
    const uint16_t *code;
    unsigned length, pc, delay, side_bits, pin;
    uint32_t x, y, osr, isr;
    int pixel, black;
    unsigned wrap_target;
} sm_t;

// Only the instruction subset used by these programs is implemented. IRQ
// writes take effect after all three SMs execute the current clock cycle.
static void tick(sm_t *sm, unsigned irq, unsigned *set, unsigned *clear) {
    sm->pixel = sm->black = 0;
    if (sm->delay) { --sm->delay; return; }
    unsigned instruction = sm->code[sm->pc];
    unsigned extra = (instruction >> 8) & 31u;
    unsigned delay = extra;
    if (sm->side_bits == 1) {
        sm->pin = extra >> 4;
        delay = extra & 15;
    } else if (sm->side_bits == 2) {
        if (extra & 16) sm->pin = (extra >> 3) & 1;
        delay = extra & 7;
    }
    unsigned next = sm->pc + 1;
    unsigned arg = instruction & 31u;
    unsigned dest = (instruction >> 5) & 7u;
    switch (instruction >> 13) {
    case 0: { // JMP, including the unconditional decrement on X-- / Y--.
        int branch;
        if (dest == 0) branch = 1;
        else if (dest == 2) branch = sm->x-- != 0;
        else { assert(dest == 4); branch = sm->y-- != 0; }
        if (branch) next = arg;
        break;
    }
    case 1: // WAIT 1 IRQ; a successful positive wait clears its flag.
        assert((instruction & 0xe0u) == 0xc0u);
        if (!(irq & (1u << arg))) return;
        *clear |= 1u << arg;
        break;
    case 3: // OUT PINS / NULL. FIFO is assumed fed, as in a healthy scanout.
        if (dest == 0) { sm->pin = 1; sm->pixel = 1; }
        else assert(dest == 3);
        break;
    case 5: { // MOV X,OSR / X,ISR / X,Y / PINS,NULL.
        assert((instruction & 0x18u) == 0);
        uint32_t value;
        switch (instruction & 7u) {
        case 2: value = sm->y; break;
        case 3: value = 0; break;
        case 6: value = sm->isr; break;
        default: assert((instruction & 7u) == 7); value = sm->osr; break;
        }
        if (dest == 0) { sm->pin = value; sm->black = 1; }
        else { assert(dest == 1); sm->x = value; }
        break;
    }
    case 6: // IRQ NOWAIT.
        assert(dest == 0);
        *set |= 1u << arg;
        break;
    case 7: // SET X / Y.
        if (dest == 1) sm->x = arg;
        else { assert(dest == 2); sm->y = arg; }
        break;
    default: assert(!"Unexpected PIO instruction");
    }
    sm->pc = next == sm->length ? sm->wrap_target : next;
    sm->delay = delay;
}

// `wide` = the rgbw programs: pixel pairs of 2 + 1 clocks (`scale` unused).
static void check_program_mode(unsigned bits, unsigned width, unsigned scale, int wide) {
    uint16_t pixels[11];
    const uint16_t *program = wide ? (bits == 6 ? rgbw_program_instructions : rgbw8_program_instructions)
                                   : (bits == 6 ? rgb_program_instructions : rgb8_program_instructions);
    unsigned rgb_length = wide ? (bits == 6 ? rgbw_wrap + 1u : rgbw8_wrap + 1u)
                               : (bits == 6 ? rgb_wrap + 1u : rgb8_wrap + 1u);
    memcpy(pixels, program, rgb_length * sizeof *pixels);
    pixels[5] |= (wide ? vga_rgb_delay_fine_wide(width) : vga_rgb_delay_fine(width, scale)) << 8;
    if (!wide) pixels[6] = (pixels[6] & ~0x1f00u) | ((scale - (bits == 6 ? 3 : 2)) << 8);
    assert(hsync_wrap + vsync_wrap + rgb_length + 2u <= 32u);
    sm_t hs = { .code = hsync_program_instructions, .length = hsync_wrap + 1,
                .side_bits = 1, .pin = 1, .osr = VGA_H_ACTIVE + VGA_H_FRONT - 2 };
    sm_t vs = { .code = vsync_program_instructions, .length = vsync_wrap + 1,
                .side_bits = 2, .pin = 1, .osr = VGA_V_ACTIVE - 1 };
    sm_t rgb = { .code = pixels, .length = rgb_length, .y = wide ? width / 2 - 1 : width - 1,
                 .isr = (wide ? vga_rgb_delay_loops_wide(width)
                              : vga_rgb_delay_loops(width, scale)) - 1,
                 .wrap_target = wide ? (bits == 6 ? rgbw_wrap_target : rgbw8_wrap_target) : 0 };
    const unsigned span = wide ? width * 3u / 2u : width * scale;   // XGA pixels
    unsigned irq = 0, h_fall = 0, v_fall = 0, last_h_fall = 0;
    unsigned vs_falls[3], vs_rises[3], n_falls = 0, n_rises = 0;
    unsigned active[2000], n_active = 0, n_rows = 0, row_pixels = 0;
    unsigned first_pixel = 0, last_pixel = 0;
    unsigned margin = (VGA_H_ACTIVE - span) / 2;
    unsigned duration = VGA_H_TOTAL * (VGA_V_TOTAL * 2u + 4u);
    for (unsigned t = 0; t < duration; ++t) {
        unsigned set = 0, clear = 0;
        unsigned old_h = hs.pin, old_v = vs.pin;
        tick(&hs, irq, &set, &clear);
        tick(&vs, irq, &set, &clear);
        tick(&rgb, irq, &set, &clear);
        irq = (irq & ~clear) | set;
        if (old_h && !hs.pin) {
            if (last_h_fall) assert(t - last_h_fall == VGA_H_TOTAL);
            h_fall = last_h_fall = t;
        }
        if (!old_h && hs.pin) assert(t - h_fall == VGA_H_SYNC);
        if (old_v && !vs.pin) {
            assert(n_falls < 3); vs_falls[n_falls++] = v_fall = t;
        }
        if (!old_v && vs.pin) {
            assert(t - v_fall == VGA_V_SYNC * VGA_H_TOTAL);
            assert(n_rises < 3); vs_rises[n_rises++] = t;
        }
        if (set & 2u) { assert(n_active < 2000); active[n_active++] = t; }
        if (rgb.pixel) {
            if (!row_pixels) {
                first_pixel = t;
                assert(t % VGA_H_TOTAL == margin);
            } else if (wide) {
                // Pairs: the first pixel lasts 2 clocks, the second 1.
                assert(t - last_pixel == (row_pixels & 1u ? 2u : 1u));
            } else assert(t - last_pixel == scale);
            last_pixel = t;
            ++row_pixels;
        }
        if (rgb.black && row_pixels) {
            // The last pixel of a wide line lasts one clock longer (exit path).
            assert(row_pixels == width && t - first_pixel == span + (wide ? 1u : 0u));
            assert(t % VGA_H_TOTAL == margin + span + (wide ? 1u : 0u));
            ++n_rows; row_pixels = 0;
        }
    }
    assert(n_rows >= 2 * VGA_V_ACTIVE && n_falls == 2 && n_rises == 2);
    assert(vs_falls[1] - vs_falls[0] == VGA_V_TOTAL * VGA_H_TOTAL);
    unsigned between = 0, last_before = 0, first_after = 0;
    for (unsigned i = 0; i < n_active; ++i) {
        if (active[i] < vs_falls[0]) last_before = active[i];
        if (!first_after && active[i] > vs_rises[0]) first_after = active[i];
        if (active[i] > vs_falls[0] && active[i] < vs_falls[1]) ++between;
    }
    assert(between == VGA_V_ACTIVE);
    // Count whole line intervals relative to active-line IRQs. The final
    // active row precedes front porch; the first follows back porch.
    assert((vs_falls[0] - last_before) / VGA_H_TOTAL == VGA_V_FRONT + 1u);
    assert((first_after - vs_rises[0] + VGA_H_TOTAL - 1u) / VGA_H_TOTAL == VGA_V_BACK);
    if (wide)
        printf("PASS: RGB%u wide: %u pixels/line in 2+1 XGA pixel pairs, centered, 1024x768\n",
               bits, width);
    else
        printf("PASS: RGB%u %ux: %u pixels/line, centered, 1024x768, H=%u clocks, V=%u lines, negative sync\n",
               bits, scale, width, VGA_H_TOTAL, VGA_V_TOTAL);
}

static void check_program(unsigned bits, unsigned width, unsigned scale) {
    check_program_mode(bits, width, scale, 0);
}

int main(void) {
    const unsigned clocks[] = {84000, 96000, 120000, 132000, 240000, 252000, 264000};
    for (unsigned i = 0; i < sizeof clocks / sizeof clocks[0]; ++i) {
        unsigned div = vga_clock_divider_256(clocks[i]);
        double pixel = clocks[i] * 256.0 / div;
        double error = pixel / VGA_PIXEL_CLOCK_KHZ - 1.0;
        assert(div >= 256 && error > -0.002 && error < 0.002);
    }
    unsigned div = vga_clock_divider_256(240000);
    double pixel = 240000.0 * 256 / div;
    printf("XGA at 240 MHz: pixel clock %.6f MHz, refresh %.6f Hz\n",
           pixel / 1000, pixel * 1000 / (VGA_H_TOTAL * VGA_V_TOTAL));
    check_program(6, 320, 3);
    check_program(6, 256, 4);
    check_program(8, 320, 3);
    check_program(8, 256, 4);
    check_program(6, 256, 3); // Non-default crop is centered dynamically too.
    check_program(8, 256, 3);
    // 3x with border-colour side margins: 8 + 320 + 8 source pixels.
    check_program(6, 336, 3);
    check_program(8, 336, 3);
    check_program(6, 272, 3);   // 256 crop with margins
    check_program(8, 272, 3);
    // Wide scanout (MZ-800 640x200): 15 + 640 + 15 packed RGB222 pixels,
    // 16 + 640 + 16 RGB332 pixels.
    check_program_mode(6, 670, 0, 1);
    check_program_mode(8, 672, 0, 1);
}
