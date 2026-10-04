// =====================================================================
// vga.h — SVGA 800x600@60 Hz scanline generátor (framebuffer 320x256)
// ---------------------------------------------------------------------
// PIO0 generuje
// hsync/vsync/rgb, jeden DMA kanál sype po řádcích do RGB FIFO a v IRQ
// se přearmuje na další řádek. Framebuffer 320x256 se při scanoutu zvětší
// 2x do SVGA obrazu 640x512 se symetrickými okraji 80/44 px. Výška 256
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
// SVGA pixel clock zůstal 40 MHz i po přepnutí taktu v platformio.ini.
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

typedef enum {
    VGA_SCALE_FULL      = 0,
    VGA_SCALE_PILLARBOX = 1
} vga_scale_t;

// Inicializuje PIO0 (SM0 hsync, SM1 vsync, SM2 rgb) + DMA + DMA_IRQ_0.
// Volej z jádra, které má obsluhovat scanline IRQ (zde Core 1).
// Vyžaduje předem nastavený sysclk podle F_CPU/PICOM8_SYS_CLOCK_KHZ.
void vga_init(vga_scale_t scale);

// SVGA režim je pevný 2x obraz s okraji; změna scale je no-op.
void vga_set_scale(vga_scale_t scale);
vga_scale_t vga_get_scale(void);

// Který výřez framebufferu se scanuje a jak zvětšený:
//   scale 2 (výchozí): celých 320x256 -> 640x512 uprostřed 800x600;
//   scale 3: výřez w x h -> 3x, tedy 256x192 zabere 768x576.
// Stroje s obrazem 256x192 (TMS9918A) tak vyplní obrazovku místo
// 512x384. x a w musí být násobky 4 (DMA čte 32bitová slova),
// w*scale <= 800 a h*scale <= 600. Generátor se restartuje, takže se volá
// z Core 1 mimo kreslení. Mimo výřez je černá.
void vga_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    uint8_t scale);

// Po dobu menu se scanuje celý framebuffer (menu kreslí i mimo výřez
// stroje). Volání vga_set_window() se přitom jen zapamatuje a nastaví se
// až při vga_menu_view(0), takže si stroj může zvětšení v menu přepnout.
void vga_menu_view(int active);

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

// Vyplní celý framebuffer jednou barvou (VGA_RGB()).
void vga_clear(uint8_t color);

// Počet dokončených snímků (inkrementuje DMA IRQ). Slouží k pacingu
// překreslení v menu bez závislosti na časovači.
uint32_t vga_frame_count(void);

#ifdef __cplusplus
}
#endif

#endif
