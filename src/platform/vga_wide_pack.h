// vga_wide_pack.h — RGB222 rows of the wide scanout (see vga.h).
#ifndef PICOM8_VGA_WIDE_PACK_H
#define PICOM8_VGA_WIDE_PACK_H

#include <stdint.h>

#ifndef __not_in_flash_func
#define __not_in_flash_func(name) name
#endif

// RGB222 wide rows: 5 six-bit pixels per word, first pixel in the low bits
// (the PIO shifts right). 20 pixels (5 words in) become 4 words out, packed
// in place: a group is loaded before its (shorter) output is stored. `half`
// 0 or 1 packs pixels 0-319 or 320-639, one half per interrupt.
static inline uint32_t __not_in_flash_func(vga_pack4)(uint32_t w) {
    w &= 0x3f3f3f3fu;               // four pixels -> 24 bits
    return (w & 0x3fu) | ((w >> 2) & 0xfc0u) | ((w >> 4) & 0x3f000u) |
           ((w >> 6) & 0xfc0000u);
}

static inline void __not_in_flash_func(vga_pack_wide)(uint8_t *line, unsigned half) {
    uint32_t *words = (uint32_t *)line;
    for (unsigned g = half * 16u; g < half * 16u + 16u; ++g) {
        const uint32_t *in = words + g * 5u;
        uint32_t c0 = vga_pack4(in[0]), c1 = vga_pack4(in[1]), c2 = vga_pack4(in[2]),
                 c3 = vga_pack4(in[3]), c4 = vga_pack4(in[4]);
        uint32_t *out = words + g * 4u;
        out[0] = c0 | (c1 & 0x3fu) << 24;
        out[1] = (c1 >> 6) | (c2 & 0xfffu) << 18;
        out[2] = (c2 >> 12) | (c3 & 0x3ffffu) << 12;
        out[3] = (c3 >> 18) | c4 << 6;
    }
}

#endif
