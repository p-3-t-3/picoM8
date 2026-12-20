// =====================================================================
// video.h — cesta obrazu ze stroje na VGA.
// ---------------------------------------------------------------------
// Core 0 jenom emuluje. Na konci snímku zavolá video_publish(), což je
// kopie stavu obrazu (VRAM + registry) do volného bufferu. Core 1 si ho
// vyzvedne přes video_consume() a teprve on z něj skládá pixely.
//
// Proč takhle: rozbalování bitů na pixely je u Ondry i TMS9918 znatelná
// práce a na Core 0 by kradla takty procesoru, který je úzké hrdlo.
// Takhle na Core 0 zůstane jedna memcpy a zbytek dělá jádro, které
// stejně jen obsluhuje VGA DMA a zvuk.
//
// Buffery jsou dva a přepínají se atomicky. Když Core 1 nestíhá, Core 0
// snímek zahodí a přepíše rozpracovaný buffer — emulace nikdy nečeká na
// vykreslení.
// =====================================================================
#ifndef PICOM8_VIDEO_H
#define PICOM8_VIDEO_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Popis obrazu jednoho stroje. Vyplní ho machines/<stroj>/ a zbytek
// systému už o konkrétním hardwaru nic vědět nemusí.
typedef struct {
    const char *name;

    uint16_t width;          // rozměr framebufferu, do kterého stroj kreslí
    uint16_t height;

    size_t snapshot_size;    // kolik bajtů zabere stav obrazu

    // Kolik snapshot bufferů alokovat: 0 nebo 2 = dvojitý buffer (výchozí),
    // 1 = jediný. Jeden buffer šetří snapshot_size RAM, ale když Core 1
    // zrovna kreslí, Core 0 nemá kam snímek uložit a zahodí ho. Pro
    // TMS9918A (16 kB VRAM na snapshot) je to jediná varianta, která se
    // vedle framebufferu a machine_ram do RP2040 vejde.
    uint8_t snapshot_slots;

    // Core 0, na konci snímku: ulož aktuální stav obrazu do dst.
    // Musí to být jen kopie dat, žádné dopočítávání pixelů.
    void (*capture)(void *dst);

    // Core 1: z uloženého stavu vykresli pixely. Framebuffer je
    // 1 bajt na pixel v RGB222, řádek má `pitch` bajtů.
    void (*render)(const void *snapshot, uint8_t *fb, unsigned pitch);

    // Current border colour in the framebuffer's pixel encoding.
    // Optional: machines without a programmable border use black.
    uint8_t (*border_color)(void);

    // Optional 640-pixel picture (Sharp MZ-800 640x200). `wide` says whether
    // the frame just rendered wants it; `wide_line` then returns the 640
    // pixels of one framebuffer row, called from the scanout interrupt.
    // Only used where the platform supports it (video_set_wide_supported).
    int (*wide)(void);
    const uint8_t *(*wide_line)(unsigned row);
} video_source_t;

// Předá se jednou při bootu; alokuje oba snapshot buffery, tedy
// 2 × snapshot_size bajtů RAM.
int  video_init(const video_source_t *source);
// Frees the snapshot buffers before Core 0 starts (cancelled machine setup).
void video_release(void);

// Zámek kolem výměny indexů mezi jádry. Na RP2040 sem patří
// critical_section, na hostiteli se nevolá nic. Musí se nastavit dřív,
// než se rozběhne Core 1.
void video_set_lock(void (*enter)(void), void (*exit_)(void));

// Core 0: zveřejní aktuální snímek. Nikdy neblokuje.
void video_publish(void);

// Core 1: vyzvedne nejnovější nezpracovaný snímek a vykreslí ho do fb.
// Vrátí 0, když od minule žádný nový nepřibyl.
int  video_consume(uint8_t *fb, unsigned pitch);

// Render core: compose an overlay into scratch rows before committing them to
// live scanout. Rows outside its range are rendered directly, as usual.
void video_set_row_overlay(unsigned first, unsigned height,
                           void (*compose)(unsigned y, uint8_t *row, unsigned width));
// The same with two row bands (for example one at the top, one at the
// bottom); an empty band has height 0.
void video_set_row_overlays(unsigned first, unsigned height,
                            unsigned first2, unsigned height2,
                            void (*compose)(unsigned y, uint8_t *row, unsigned width));
uint8_t *video_row_begin(unsigned y, uint8_t *dst, uint8_t *scratch);
void video_row_end(unsigned y, uint8_t *dst, uint8_t *row, unsigned width);

// Output backends use this to fill the area outside the scaled image.
uint8_t video_border_color(void);

// Wide scanout: the platform says whether it can show 640-pixel rows; the
// machine renders its normal framebuffer picture otherwise. After a frame
// the output backend asks for the line source (NULL = normal scanout).
void video_set_wide_supported(int supported);
int video_wide_supported(void);
typedef const uint8_t *(*video_wide_line_fn)(unsigned row);
video_wide_line_fn video_wide_line(void);

// Kolik snímků Core 0 zahodil, protože Core 1 nestíhal. Diagnostika.
uint32_t video_dropped_frames(void);

#ifdef __cplusplus
}
#endif

#endif
