// HDMI output behind picoM8's vga.h (see circle_vga.cpp).
#ifndef RASPIM8_CIRCLE_VGA_H
#define RASPIM8_CIRCLE_VGA_H

#include <circle/bcmframebuffer.h>

// Sets the RGB332 palette and initialises the 800x600x8, double-buffered
// frame buffer. Core 0, before the scanout core starts.
bool raspim8_vga_attach(CBcmFrameBuffer *frame_buffer);

// Never returns: scales the framebuffer into HDMI and flips on vsync.
// Runs alone on its own core.
void raspim8_vga_scanout_loop(void);

#endif
