#ifndef PICOM8_VGA_TIMING_H
#define PICOM8_VGA_TIMING_H

#include <stdint.h>

// VESA DMT 1024x768 progressive at 60 Hz, negative H/V sync.
// Reference: Linux drm_edid.c, DMT mode 0x10.
#define VGA_PIXEL_CLOCK_KHZ 65000u
#define VGA_H_ACTIVE 1024u
#define VGA_H_FRONT 24u
#define VGA_H_SYNC 136u
#define VGA_H_BACK 160u
#define VGA_H_TOTAL (VGA_H_ACTIVE + VGA_H_FRONT + VGA_H_SYNC + VGA_H_BACK)
#define VGA_V_ACTIVE 768u
#define VGA_V_FRONT 3u
#define VGA_V_SYNC 6u
#define VGA_V_BACK 29u
#define VGA_V_TOTAL (VGA_V_ACTIVE + VGA_V_FRONT + VGA_V_SYNC + VGA_V_BACK)

// All three SMs use the same clock, so fractional divider rounding cannot
// make pixel data drift against horizontal sync. Units are 1/256 sysclk.
static inline uint32_t vga_clock_divider_256(uint32_t sys_clock_khz) {
    return (sys_clock_khz * 256u + VGA_PIXEL_CLOCK_KHZ / 2u) / VGA_PIXEL_CLOCK_KHZ;
}

// Four PIO clocks from HS IRQ0 to RGB's MOV X,ISR: WAIT/IRQ handoff
// between the three synchronous state machines. Each black loop is 20 clocks;
// MOV X,ISR and MOV X,Y consume one clock each, plus the fine delay.
static inline uint32_t vga_rgb_prefix_cycles(uint16_t width, uint8_t scale) {
    return VGA_H_BACK + (VGA_H_ACTIVE - (uint32_t)width * scale) / 2u - 4u;
}
static inline uint32_t vga_rgb_delay_loops(uint16_t width, uint8_t scale) {
    return (vga_rgb_prefix_cycles(width, scale) - 2u) / 20u;
}
static inline uint32_t vga_rgb_delay_fine(uint16_t width, uint8_t scale) {
    return (vga_rgb_prefix_cycles(width, scale) - 2u) % 20u;
}

// Wide scanout (640-pixel machines, rgbw programs): at the XGA pixel clock,
// a pixel pair takes 3 clocks (2 + 1), so a line of `width` pixels is
// width * 3 / 2 XGA pixels wide. Same IRQ handoff as the other programs.
static inline uint32_t vga_rgb_prefix_cycles_wide(uint16_t width) {
    return VGA_H_BACK + (VGA_H_ACTIVE - (uint32_t)width * 3u / 2u) / 2u - 4u;
}
static inline uint32_t vga_rgb_delay_loops_wide(uint16_t width) {
    return (vga_rgb_prefix_cycles_wide(width) - 2u) / 20u;
}
static inline uint32_t vga_rgb_delay_fine_wide(uint16_t width) {
    return (vga_rgb_prefix_cycles_wide(width) - 2u) % 20u;
}

#endif
