// Pi display output behind picoM8's vga.h (see circle_vga.cpp).
#ifndef RASPIM8_CIRCLE_VGA_H
#define RASPIM8_CIRCLE_VGA_H

#include <circle/bcmframebuffer.h>

#define RASPIM8_DISPLAY_W 1024u
#define RASPIM8_DISPLAY_H 768u

// Sets the profile's palette and initialises the 1024x768x8, double-buffered
// frame buffer. Core 0, before the scanout core starts.
bool raspim8_vga_attach(CBcmFrameBuffer *frame_buffer);

// Fill the logical framebuffer with bars, all 64 RGB222 colours, ramps
// and a checkerboard. Call before scanout starts; uses full menu geometry.
void raspim8_vga_test_pattern(void);

// Never returns: scales the framebuffer into the display and flips on vsync.
// Runs alone on its own core.
void raspim8_vga_scanout_loop(void);

#endif
