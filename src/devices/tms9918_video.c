// =====================================================================
// tms9918_video.c — TMS9918A v obrazové pipeline picoM8.
// ---------------------------------------------------------------------
// Renderer na Core 1 čte ŽIVOU instanci VDP, nedělá se snapshot. Důvod je
// RAM: VRAM má 16 kB a vedle framebufferu (80 kB), machine_ram (64 kB)
// a samotného VDP už se na haldě RP2040 žádná kopie nevejde. Pipeline se
// proto používá jen jako signál „je nový snímek“, snapshot je prázdný.
//
// Cena je trhání obrazu, když stroj přepisuje VRAM zrovna během kreslení.
// Hry zapisují převážně v přerušení na začátku snímku, tedy dřív, než se
// Core 1 dostane k odpovídajícím řádkům. Stavové bity spritů (kolize,
// 5. sprite) renderer zapisuje rovnou do živé instance, takže na rozdíl
// od snapshotové cesty nemají zpoždění snímku.
//
// Obraz VDP je 256x192 se standardním borderem 320x240; framebuffer má
// 256 řádků, takže nahoře a dole zbude 8 řádků barvy borderu.
// =====================================================================
#include "tms9918.h"

#include <string.h>

#define FB_W        320                             // framebuffer picoM8
#define FB_H        256
#define SCREEN_Y0   ((FB_H - VDP_SCREEN_H) / 2)     // 8

static tms9918_t *live_vdp;

void tms9918_video_bind(tms9918_t *live) {
    live_vdp = live;
}

// Core 0: snapshot se nedělá, snímek se jen ohlásí Core 1.
static void tms9918_capture(void *dst) {
    (void)dst;
}

// Core 1: 320x240 obrazu VDP doprostřed framebufferu, zbytek border.
static void tms9918_render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    (void)snapshot;
    tms9918_t *v = live_vdp;
    if (!v) return;

    vdp_begin_frame(v);
    for (int y = 0; y < VDP_SCREEN_H; ++y)
        vdp_render_screen_line_rgb222(v, y,
                                      fb + (size_t)(SCREEN_Y0 + y) * pitch);
    vdp_end_frame(v);

    // Okraje nad a pod obrazem VDP mají barvu borderu, ne černou.
    uint8_t border = vdp_palette_rgb222[v->regs[7] & 0x0F];
    for (int y = 0; y < SCREEN_Y0; ++y) {
        memset(fb + (size_t)y * pitch, border, FB_W);
        memset(fb + (size_t)(SCREEN_Y0 + VDP_SCREEN_H + y) * pitch, border,
               FB_W);
    }
}

static uint8_t tms9918_border_color(void) {
    return live_vdp ? vdp_palette_rgb222[live_vdp->regs[7] & 0x0F] : 0;
}

const video_source_t tms9918_video_source = {
    .name = "TMS9918A 256x192",
    .width = FB_W,
    .height = FB_H,
    // Snapshot je prázdný (viz komentář nahoře), pipeline nese jen signál.
    .snapshot_size = 1,
    .snapshot_slots = 1,
    .capture = tms9918_capture,
    .render = tms9918_render,
    .border_color = tms9918_border_color,
};
