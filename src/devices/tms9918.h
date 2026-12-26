// =====================================================================
// tms9918.h — videoprocesor TMS9918A jako sdílená periferie picoM8.
// ---------------------------------------------------------------------
// Line renderer derived from TMS9918.js in the SORD M5 web emulator.
// SORD M5 and MSX1 each bind a tms9918_t instance to the shared video path.
//
// Stroj drží vlastní instanci `tms9918_t`,
// obsluhuje z ní porty a jednou za snímek ji předá obrazové pipeline přes
// tms9918_video_bind() + `tms9918_video_source`.

#ifndef PICOM8_TMS9918_H
#define PICOM8_TMS9918_H

#include <stdint.h>
#include "../core/video.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VDP_WIDTH        256
#define VDP_HEIGHT       192
#define VDP_SCREEN_W     320   // plátno VGA framebufferu
#define VDP_SCREEN_H     240   // framebuffer má 256 řádků: 8 px borderu navíc
#define VDP_BORDER_X     ((VDP_SCREEN_W - VDP_WIDTH)  / 2)   // 32
#define VDP_BORDER_Y     ((VDP_SCREEN_H - VDP_HEIGHT) / 2)   // 24

typedef enum {
    VDP_MODE_GRAPHICS_I,
    VDP_MODE_GRAPHICS_II,
    VDP_MODE_MULTICOLOR,
    VDP_MODE_TEXT,
    // Undocumented combinations the real chip still displays:
    VDP_MODE_TEXT_BITMAP,         // M1+M3: text, Graphics II addressing
    VDP_MODE_MULTICOLOR_BITMAP,   // M2+M3: multicolor, Graphics II addressing
    VDP_MODE_ILLEGAL              // M1+M2 (+M3): 40 columns of fg/bg stripes
} vdp_mode_t;

// Decoded Sprite Attribute Table entry.
typedef struct {
    uint8_t  index;
    int16_t  x;               // rawX - (earlyClock ? 32 : 0)
    int16_t  y;               // rawY + 1, E1h.. přeteklé dolů na -31..0
    uint16_t pattern_addr;    // absolutní adresa vzoru ve VRAM
    uint8_t  color;           // colorByte & 0x0F
    uint8_t  size;            // 8 | 16
    uint8_t  magnified;       // 0 | 1
    uint8_t  displayed_size;  // size << magnified
} vdp_sprite_t;

typedef struct {
    uint8_t  vram[0x4000];
    uint8_t  regs[8];
    uint8_t  status;          // Core 0 only: bit 7 (F, VBlank)
    uint16_t address;
    uint8_t  control_latch;
    uint8_t  control_first;
    uint8_t  read_ahead;

    // Per-frame sprite cache.
    vdp_sprite_t sprites[32];
    uint8_t  sprite_count;
    uint8_t  last_sprite_processed;

    // Sprite status from the renderer, which runs on Core 1 on the board.
    // Every value has one writer so nothing is lost between the cores: the
    // renderer counts collision / fifth-sprite events, Core 0 acknowledges
    // them on a status read. A flag is set while count != ack.
    volatile uint8_t coll_count, coll_ack;
    volatile uint8_t fifth_count, fifth_ack;
    volatile uint8_t status_number;   // status bits 0-4 (renderer writes)
} tms9918_t;

// --- port interface ------------------------------------------------
void    vdp_reset(tms9918_t *v);
void    vdp_write_control(tms9918_t *v, uint8_t value);
void    vdp_write_data(tms9918_t *v, uint8_t value);
uint8_t vdp_read_data(tms9918_t *v);
uint8_t vdp_read_status(tms9918_t *v);
void    vdp_begin_vblank(tms9918_t *v);           // status |= 0x80
int     vdp_interrupt_enabled(const tms9918_t *v);

// --- helpers -------------------------------------------------------
void    vdp_set_register(tms9918_t *v, uint8_t index, uint8_t value);
void    vdp_set_write_address(tms9918_t *v, uint16_t address);
void    vdp_write_block(tms9918_t *v, uint16_t address,
                        const uint8_t *data, uint32_t len);

vdp_mode_t vdp_mode(const tms9918_t *v);

// --- řádkové renderování ---------------------------------------------
void vdp_begin_frame(tms9918_t *v);
// out = 256 rozřešených indexů palety 0..15 (řádek y = 0..191)
void vdp_render_line(tms9918_t *v, int y, uint8_t *out);
void vdp_end_frame(tms9918_t *v);

// Kompletní řádek VGA plátna 320 px v RGB222 vč. borderu
// (screen_y = 0..239). Volat mezi begin/end_frame.
void vdp_render_screen_line_rgb222(tms9918_t *v, int screen_y,
                                   uint8_t *out320);

// Paleta: index 0..15 -> RGB222 (bity [5:4]=R [3:2]=G [1:0]=B)
extern const uint8_t vdp_palette_rgb222[16];

// --- napojení na obrazovou pipeline picoM8 ---------------------------
// Stroj řekne, která instance je ta živá, a do `video` si dá
// `&tms9918_video_source`. Renderer na Core 1 kreslí přímo z ní; snapshot
// se kvůli RAM nedělá (16 kB VRAM), viz tms9918_video.c.
void tms9918_video_bind(tms9918_t *live);
extern const video_source_t tms9918_video_source;

#ifdef __cplusplus
}
#endif

#endif
