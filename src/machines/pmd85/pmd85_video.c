#include "pmd85.h"

#include <string.h>

#include "vga_color.h"

#define PMD_FB_W 320
#define PMD_FB_H PMD85_SCREEN_H
#define PMD_X0   ((PMD_FB_W - PMD85_SCREEN_W) / 2)

// Bity 6-7 každého bajtu VRAM jsou barevný atribut té šestice pixelů
// (0..3). Režim říká, jakou barvou se atribut rozsvítí a jestli bliká —
// stejný model jako screen.js webového emulátoru pmd85.
// Viz https://pmd85.borik.net/wiki/VideoRAM
typedef struct {
    const char *name;
    uint8_t ink[4];         // barva atributu 0..3
    uint8_t blink_mask;     // které atributy blikají (bit 0..3)
} pmd85_palette_t;

static const pmd85_palette_t palettes[PMD85_VIDEO_MODE_COUNT] = {
    [PMD85_VIDEO_COLOR] = {
        // RGB 85-1/2/2A: zelená, žlutá (D6 přidá červenou), tyrkysová (D7
        // přidá modrou), bílá (obojí).
        "Barva 85-1/2",
        { VGA_RGB4(0, 3, 0), VGA_RGB4(3, 3, 0),
          VGA_RGB4(0, 3, 3), VGA_RGB4(3, 3, 3) },
        0x0u,
    },
    [PMD85_VIDEO_COLOR3] = {
        "Barva 85-3",
        { VGA_RGB4(0, 3, 0), VGA_RGB4(3, 0, 0),
          VGA_RGB4(1, 1, 3), VGA_RGB4(3, 1, 3) },
        0x0u,
    },
    [PMD85_VIDEO_MONO_GREEN] = {
        // TV/CV: monofosfor, plný a snížený jas, atributy 2 a 3 blikají.
        "Mono zelená",
        { VGA_RGB4(0, 3, 1), VGA_RGB4(0, 1, 0),
          VGA_RGB4(0, 3, 1), VGA_RGB4(0, 1, 0) },
        0xCu,
    },
    [PMD85_VIDEO_GREY] = {
        "Mono šedá",
        { VGA_RGB4(3, 3, 3), VGA_RGB4(2, 2, 2),
          VGA_RGB4(3, 3, 3), VGA_RGB4(2, 2, 2) },
        0xCu,
    },
    // Mato ignores bits 6-7: one colour, the webulator's screen colours.
    [PMD85_VIDEO_MATO_WHITE] = {
        "Bílá",
        { VGA_RGB4(3, 3, 3), VGA_RGB4(3, 3, 3),
          VGA_RGB4(3, 3, 3), VGA_RGB4(3, 3, 3) },
        0x0u,
    },
    [PMD85_VIDEO_MATO_GREEN] = {
        "Zelená",
        { VGA_RGB4(0, 3, 1), VGA_RGB4(0, 3, 1),
          VGA_RGB4(0, 3, 1), VGA_RGB4(0, 3, 1) },
        0x0u,
    },
    [PMD85_VIDEO_MATO_AMBER] = {
        "Jantar",
        { VGA_RGB4(3, 2, 0), VGA_RGB4(3, 2, 0),
          VGA_RGB4(3, 2, 0), VGA_RGB4(3, 2, 0) },
        0x0u,
    },
};

static uint8_t video_mode_index = PMD85_VIDEO_COLOR;

static const pmd85_palette_t *palette_for_mode(uint8_t mode) {
    if (mode >= PMD85_VIDEO_MODE_COUNT) mode = PMD85_VIDEO_COLOR;
    return &palettes[mode];
}

int pmd85_video_mode_get(void) { return video_mode_index; }

void pmd85_video_mode_set(int mode) {
    if (mode >= 0 && mode < PMD85_VIDEO_MODE_COUNT)
        video_mode_index = (uint8_t)mode;
}

const char *pmd85_video_mode_name(int mode) {
    return palette_for_mode((uint8_t)mode)->name;
}

int pmd85_video_mode_next(int mode) {
    if (mode >= PMD85_VIDEO_MATO_WHITE)
        return mode + 1 < PMD85_VIDEO_MODE_COUNT ? mode + 1 : PMD85_VIDEO_MATO_WHITE;
    return (mode + 1) % PMD85_VIDEO_PMD_COUNT;
}

uint8_t pmd85_video_mode_swatch(int mode) {
    return palette_for_mode((uint8_t)mode)->ink[0];
}

static uint8_t attr_color(const pmd85_palette_t *palette, uint8_t attr,
                          uint8_t blink_on) {
    if ((palette->blink_mask & (1u << attr)) && !blink_on)
        return 0x00;
    return palette->ink[attr];
}

static void pmd85_capture(void *dst) {
    static uint8_t frame;
    pmd85_video_snapshot_t *snap = (pmd85_video_snapshot_t *)dst;
    const uint8_t *vram = pmd85_ram() + PMD85_VRAM_START;
    for (unsigned y = 0; y < PMD_FB_H; ++y)
        memcpy(snap->vram + y * PMD85_VIDEO_COLS,
               vram + y * PMD85_VRAM_ROW, PMD85_VIDEO_COLS);
    snap->video_mode = (uint8_t)pmd85_video_mode_get();
    snap->blink_on = ((frame++ >> 5) & 1u) == 0;
}

static void pmd85_render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    const pmd85_video_snapshot_t *snap =
        (const pmd85_video_snapshot_t *)snapshot;
    const pmd85_palette_t *palette = palette_for_mode(snap->video_mode);
    uint8_t scratch[PMD_FB_W];

    for (unsigned y = 0; y < PMD_FB_H; ++y) {
        // Framebuffer čte DMA průběžně, takže každý pixel se smí zapsat jen
        // jednou. Mazání celého řádku předem by rozsvícené body na chvilku
        // zhaslo a trefený scanline pak na obrazovce problikne.
        uint8_t *live = fb + (size_t)y * pitch;
        uint8_t *row = video_row_begin(y, live, scratch);
        uint8_t *dst = row;
        memset(dst, 0, PMD_X0);
        dst += PMD_X0;

        const uint8_t *src = snap->vram + (size_t)y * PMD85_VIDEO_COLS;
        for (unsigned col = 0; col < PMD85_VIDEO_COLS; ++col) {
            uint8_t value = src[col];
            uint8_t fg = attr_color(palette, (uint8_t)(value >> 6),
                                    snap->blink_on);
            for (uint8_t bit = 0x01; bit < 0x40; bit <<= 1)
                *dst++ = (value & bit) ? fg : 0x00;
        }
        memset(dst, 0, PMD_FB_W - PMD_X0 - PMD85_SCREEN_W);
        video_row_end(y, live, row, PMD_FB_W);
    }
}

const video_source_t pmd85_video_source = {
    .name = "PMD 85 288x256",
    .width = PMD_FB_W,
    .height = PMD_FB_H,
    .snapshot_size = sizeof(pmd85_video_snapshot_t),
    .capture = pmd85_capture,
    .render = pmd85_render,
};
