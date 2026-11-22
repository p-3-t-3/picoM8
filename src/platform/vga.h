// =====================================================================
// vga.h — Pico XGA 1024x768@60 Hz scanout (framebuffer 320x256)
// ---------------------------------------------------------------------
// PIO0 generuje
// hsync/vsync/rgb, jeden DMA kanál sype po řádcích do RGB FIFO a v IRQ
// se přearmuje na další řádek. Framebuffer 320x256 se při scanoutu zvětší
// 3x do XGA obrazu 960x768 s vodorovnými okraji 32 px. Výška 256
// je kvůli PMD 85 (288x256); Ondra kreslí 255 řádků a poslední zůstane
// černý.
// Framebuffer je 1 bajt/pixel; rozdělení bitů na kanály má vga_color.h.
//
// Zapojení je věc desky a vybírá se profilem PICOM8_VGA_RGB_BITS
// v platformio.ini. Rezistorový DAC, vše proti VGA konektoru:
//
// A) 6 bitů, RGB222 (deska picoM8):
//   GPIO0 B0 -> 820R -> VGA 3 (Blue)     GPIO4 R0 -> 820R -> VGA 1 (Red)
//   GPIO1 B1 -> 390R -> VGA 3            GPIO5 R1 -> 390R -> VGA 1
//   GPIO2 G0 -> 820R -> VGA 2 (Green)    GPIO6 HSYNC -> 100R -> VGA 13
//   GPIO3 G1 -> 390R -> VGA 2            GPIO7 VSYNC -> 100R -> VGA 14
//   GND -> VGA 5,6,7,8,10
//
// B) 8 bitů, RGB332 (deska s kombinovaným sync):
//   GPIO0..1 B0,B1  -> VGA 3 (Blue)      GPIO5..7 R0..R2 -> VGA 1 (Red)
//   GPIO2..4 G0..G2 -> VGA 2 (Green)     GPIO8 CSYNC     -> VGA 13
//   GND -> VGA 5,6,7,8,10
//   VGA 14 deska nemá; GP9 patří reproduktoru.
//
// PICOM8_VGA_SYNC_COMPOSITE=1 posílá kombinovaný HSYNC+VSYNC jediným
// pinem (VGA 13) a druhý sync pin uvolní — u desky A tím zbyde GPIO7 na
// PWM zvuk, u desky B je to jediná možnost. PICOM8_VGA_SYNC_INVERT=1
// otočí polaritu sync pinu, když monitor čeká aktivní nulu.
//
// vga_init() očekává, že systémový takt odpovídá F_CPU, případně build
// definici PICOM8_SYS_CLOCK_KHZ. PIO děličky se dopočítají tak, aby
// XGA pixel clock zůstal přibližně 65 MHz i po přepnutí taktu.
// =====================================================================
#ifndef VGA_H
#define VGA_H

#include <stdint.h>

#include "vga_color.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VGA_FB_W 320
#define VGA_FB_H 256

// Both platforms use integer XGA 3x/4x views.
#define VGA_DEFAULT_SCALE 3
#define VGA_ZOOM_SCALE 4

#ifndef PICOM8_ENABLE_SCANLINES
#define PICOM8_ENABLE_SCANLINES 0
#endif

typedef enum {
    VGA_SCALE_FULL      = 0,
    VGA_SCALE_PILLARBOX = 1
} vga_scale_t;

// Inicializuje PIO0 (SM0 hsync, SM1 vsync, SM2 rgb) + DMA + DMA_IRQ_0.
// Volej z jádra, které má obsluhovat scanline IRQ (zde Core 1).
// Vyžaduje předem nastavený sysclk podle F_CPU/PICOM8_SYS_CLOCK_KHZ.
void vga_init(vga_scale_t scale);

// Legacy scaling API: vga_set_window() chooses the integer zoom.
void vga_set_scale(vga_scale_t scale);
vga_scale_t vga_get_scale(void);

// Views: 3x full 320x256 -> 960x768, or 4x 256x192 -> 1024x768.
// Use VGA_DEFAULT_SCALE / VGA_ZOOM_SCALE on both platforms.
// x and w must be multiples of 4 (32-bit DMA). The view must fit the
// active display. Call on the render core outside drawing; scanout restarts.
void vga_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    uint8_t scale);

// Po dobu menu se scanuje celý framebuffer (menu kreslí i mimo výřez
// stroje). Volání vga_set_window() se přitom jen zapamatuje a nastaví se
// až při vga_menu_view(0), takže si stroj může zvětšení v menu přepnout.
void vga_menu_view(int active);

#if PICOM8_ENABLE_SCANLINES
// Scanout effect, off at boot. Blank the last repeated output line of
// each source row (3x: image/image/black; 4x: three image lines/black). The framebuffer
// stays intact. Menus temporarily bypass the effect without losing the setting.
void vga_set_scanlines(int enabled);
int vga_get_scanlines(void);
#endif

// Během zápisu do interní flash odpojí pouze RGB+DMA. HSYNC/VSYNC běží dál,
// takže monitor neztratí synchronizaci.
void vga_suspend(void);
void vga_resume(void);

// Úplně restartuje PIO+DMA generátor při zachování framebufferu. Používá se
// po přechodu z menu zpět do emulace, když je potřeba obnovit fázi RGB/DMA
// vůči synchronizaci.
void vga_resync(void);

// Ukazatel na framebuffer [256][320], 1 bajt/pixel v rozvržení podle
// profilu desky (VGA_RGB() ve vga_color.h). Renderer do něj
// zapisuje přímo; DMA jej zároveň čte (možný tearing, pro první verzi
// akceptovaný — dvojitý buffer se do RAM RP2040 vedle emulátoru nevejde).
uint8_t (*vga_framebuffer(void))[VGA_FB_W];

// Wide scanout for 640-pixel modes (Sharp MZ-800 640x200). The vertical
// layout stays the 320x256 view at 3x; every row is VGA_WIDE_W pixels in
// pairs of 2 + 1 XGA pixels, so the picture is as wide as the 320 view and
// every edge stays on the XGA pixel grid (half-pixel edges shimmer). The DMA
// interrupt asks `line` for each framebuffer row three scanlines before it
// is shown (one call per interrupt, well under a line); the returned 640
// bytes must stay valid until the row after next has been asked for, and
// the driver may repack them in place (RGB222: 5 pixels per word, in the
// following interrupts). It runs in the interrupt, from RAM. NULL returns to
// the normal framebuffer scanout. Menus always use the normal one; the choice
// is restored when they close. Render core only; the scanout restarts.
#define VGA_WIDE_W 640
typedef const uint8_t *(*vga_wide_line_fn)(unsigned row);
void vga_set_wide(vga_wide_line_fn line);

// Border colour of the side margins the scaled window leaves free (3x:
// 32 px left and right). Render core, once per frame; menus show black.
void vga_set_border(uint8_t color);

// Vyplní celý framebuffer jednou barvou (VGA_RGB()).
void vga_clear(uint8_t color);

// Počet dokončených snímků (inkrementuje DMA IRQ). Slouží k pacingu
// překreslení v menu bez závislosti na časovači.
uint32_t vga_frame_count(void);

#ifdef __cplusplus
}
#endif

#endif
