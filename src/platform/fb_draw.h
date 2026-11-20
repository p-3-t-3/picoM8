// =====================================================================
// fb_draw.h — kreslení textu a obdélníků do VGA framebufferu
// ---------------------------------------------------------------------
// Vytaženo z cartridge_menu.c, aby font 5x7 (480 B) a pomocníci nemuseli
// existovat dvakrát, když přibylo konfigurační menu. Kreslí se přímo do
// framebufferu (1 bajt/pixel, viz vga_color.h), žádné mezivrstvy.
//
// Used by menus and overlays on the render core. Scanout reads the live
// framebuffer continuously; overlays compose text offscreen before copying it.
// =====================================================================
#ifndef FB_DRAW_H
#define FB_DRAW_H

#include <stdint.h>
#include <stddef.h>
#include "vga.h"

#ifdef __cplusplus
extern "C" {
#endif

// Společná paleta menu navazuje na boot logo: černá, bílá, zelená, amber.
// Vybraný řádek používá tmavě modrou kvůli čitelnosti barev monitoru.
#define C_BG      VGA_RGB4(0,0,0)   // černá
#define C_PANEL   VGA_RGB4(0,0,0)   // černý panel
#define C_TEXT    VGA_RGB4(3,3,3)   // bílá
#define C_DIM     VGA_RGB4(0,2,1)   // tlumená zelená
#define C_SEL     VGA_RGB4(0,0,1)   // kontrastní vybraný řádek
#define C_ACCENT  VGA_RGB(0x00,0xAA,0x55)  // zelená z loga

// Načte ukazatel na framebuffer. Volej před prvním kreslením.
void fb_draw_begin(void);

void fb_fill_rect(int x, int y, int w, int h, uint8_t col);

// scale = násobek velikosti fontu, with_bg = kreslit i pozadí znaku.
void fb_draw_char(int x, int y, char ch, uint8_t fg, uint8_t bg,
                  int scale, int with_bg);
void fb_draw_text(int x, int y, const char *s, uint8_t fg, uint8_t bg,
                  int scale, int with_bg);

// Šířka textu v pixelech (znak = 6 px * scale) — pro centrování a pro
// kontrolu, že se řádek vejde do VGA_FB_W.
int fb_text_width(const char *s, int scale);

// Single-row text composition for overlays: row -2..6 includes accents.
// The destination is a caller-owned row, not the live framebuffer.
void fb_text_scanline(const char *text, int row, uint8_t *pixels, unsigned width,
                      uint8_t fg, uint8_t bg);
// UTF-8-safe truncation to font cells, ending with "..." if needed.
void fb_text_ellipsize(char *dst, size_t size, const char *text, unsigned max_chars);

#ifdef __cplusplus
}
#endif

#endif
