#ifndef PICOM8_VGA_LINE_MAP_H
#define PICOM8_VGA_LINE_MAP_H

#include <stdint.h>

#define VGA_LINE_BLACK UINT16_MAX

// The DMA generator uses this table to repeat source rows or select its
// existing black row. No framebuffer copy or extra per-line IRQ work.
static inline void vga_build_line_map(uint16_t *map, uint32_t output_height,
                                      uint16_t source_y, uint16_t source_height,
                                      uint8_t scale, int scanlines) {
    const uint32_t image_height = (uint32_t)source_height * scale;
    const uint32_t top = (output_height - image_height) / 2u;
    for (uint32_t y = 0; y < output_height; ++y) {
        if (y < top || y >= top + image_height ||
            (scanlines && (y - top) % scale == scale - 1u))
            map[y] = VGA_LINE_BLACK;
        else
            map[y] = (uint16_t)(source_y + (y - top) / scale);
    }
}

#endif
