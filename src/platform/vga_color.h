// =====================================================================
// vga_color.h — formát pixelu framebufferu podle zapojení desky
// ---------------------------------------------------------------------
// Framebuffer je vždy 1 bajt na pixel, ale kolik bitů má který kanál
// záleží na rezistorovém DAC konkrétní desky. Bit 0 jde vždy na GP0:
//
//   PICOM8_VGA_RGB_BITS=6 (výchozí, deska picoM8) — RGB222
//     [5:4]=R [3:2]=G [1:0]=B, RGB na GP0..5, sync na GP6 (VSYNC GP7)
//   PICOM8_VGA_RGB_BITS=8 (deska s CSYNC) — RGB332
//     [7:5]=R [4:2]=G [1:0]=B, RGB na GP0..7, CSYNC na GP8
//
// Palety strojů se proto píšou přes VGA_RGB() z 24bitových kanálů a
// kvantizaci na 2 nebo 3 bity řeší profil. Žádný stroj tak nemá v kódu
// zapojení desky.
// =====================================================================
#ifndef PICOM8_VGA_COLOR_H
#define PICOM8_VGA_COLOR_H

#include <stdint.h>

#ifndef PICOM8_VGA_RGB_BITS
#define PICOM8_VGA_RGB_BITS 6
#endif

#if PICOM8_VGA_RGB_BITS == 6
#define VGA_R_BITS 2
#define VGA_G_BITS 2
#define VGA_B_BITS 2
#elif PICOM8_VGA_RGB_BITS == 8
#define VGA_R_BITS 3
#define VGA_G_BITS 3
#define VGA_B_BITS 2
#else
#error "PICOM8_VGA_RGB_BITS musí být 6 (RGB222) nebo 8 (RGB332)"
#endif

#define VGA_B_SHIFT 0
#define VGA_G_SHIFT (VGA_B_SHIFT + VGA_B_BITS)
#define VGA_R_SHIFT (VGA_G_SHIFT + VGA_G_BITS)

#define VGA_CHAN_MAX(bits) ((1u << (bits)) - 1u)

// Kanál 0..255 -> `bits` bitů, zaokrouhleno na nejbližší úroveň. 0 dá 0
// a 255 vždy plný rozsah, takže bílá zůstane bílá na obou deskách.
#define VGA_QUANT(v, bits) \
    ((uint32_t)(((uint32_t)(v) * VGA_CHAN_MAX(bits) + 127u) / 255u))

// Kanonický zápis barvy: kanály 0..255 jako v 24bitové paletě stroje.
#define VGA_RGB(r, g, b) (uint8_t)(                  \
    (VGA_QUANT(r, VGA_R_BITS) << VGA_R_SHIFT) |      \
    (VGA_QUANT(g, VGA_G_BITS) << VGA_G_SHIFT) |      \
    (VGA_QUANT(b, VGA_B_BITS) << VGA_B_SHIFT))

// Zkratka pro čtvrtiny rozsahu (0..3), jak se barvy psaly v době, kdy
// měl každý kanál pevně 2 bity. Na RGB222 dá bajt na bit shodný se
// starým makrem RGB222(), na RGB332 se čtvrtiny rozprostřou na 0/2/5/7.
#define VGA_RGB4(r, g, b) VGA_RGB((r) * 85u, (g) * 85u, (b) * 85u)

#endif
