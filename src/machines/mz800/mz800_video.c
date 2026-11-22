// mz800_video.c — GDG picture on the picoM8 framebuffer (Core 1).
// ---------------------------------------------------------------------
// Like the TMS9918A path, the renderer reads the LIVE VRAM: a 16 kB
// snapshot would not fit beside the framebuffer and machine_ram. The
// pipeline only signals "new frame".
//
// The 320x200 canvas sits in the middle of the 320x256 framebuffer with
// 28 border rows above and below (MZ-800: CF06 border colour, MZ-700:
// black). Phase 1 squeezes 640x200 into 320 pixels: two neighbouring
// pixels are ORed, so hi-res text stays readable until phase 2 adds a
// 640-pixel scanout.
#include "mz800.h"
#include "../../platform/vga_color.h"

#include <string.h>

#define FB_W        320
#define FB_H        256
#define SCREEN_Y0   ((FB_H - MZ800_SCREEN_H) / 2)      // 28

// GDG IGRB output: 0-7 dark shades (7 = light grey), 8 dark grey,
// 9-15 the intensified colours.
#if PICOM8_VGA_RGB_BITS >= 8
// Calibrated against real hardware by mz800emu (webulator RGBI table).
static const uint8_t igrb[16] = {
    VGA_RGB(0x00, 0x00, 0x00), VGA_RGB(0x40, 0x40, 0xac),
    VGA_RGB(0xd0, 0x34, 0x00), VGA_RGB(0xb4, 0x0c, 0x8c),
    VGA_RGB(0x40, 0x6c, 0x00), VGA_RGB(0x24, 0xcc, 0xff),
    VGA_RGB(0xe8, 0xd4, 0x30), VGA_RGB(0xd0, 0xd0, 0xd0),
    VGA_RGB(0x84, 0x84, 0x84), VGA_RGB(0x00, 0x8c, 0xe8),
    VGA_RGB(0xff, 0x00, 0x00), VGA_RGB(0xf0, 0x54, 0xcc),
    VGA_RGB(0x54, 0xff, 0x54), VGA_RGB(0x80, 0xff, 0xff),
    VGA_RGB(0xff, 0xff, 0x28), VGA_RGB(0xff, 0xff, 0xff),
};
#else
// Two bits per channel would merge several calibrated entries, so the
// dark set uses level 2, the bright set level 3 with a level-1 tint.
static const uint8_t igrb[16] = {
    VGA_RGB4(0, 0, 0), VGA_RGB4(0, 0, 2), VGA_RGB4(2, 0, 0), VGA_RGB4(2, 0, 2),
    VGA_RGB4(0, 2, 0), VGA_RGB4(0, 2, 2), VGA_RGB4(2, 2, 0), VGA_RGB4(2, 2, 2),
    VGA_RGB4(1, 1, 1), VGA_RGB4(1, 1, 3), VGA_RGB4(3, 1, 1), VGA_RGB4(3, 1, 3),
    VGA_RGB4(1, 3, 1), VGA_RGB4(1, 3, 3), VGA_RGB4(3, 3, 1), VGA_RGB4(3, 3, 3),
};
#endif

static uint8_t current_border;

// Hardware scroll (gdg.js displayLine): SSA/SEA in 8-line blocks,
// SOF in 1/5-line units.
static int display_line(const mz800_gdg_view_t *g, int y) {
    int start = (g->ssa / 5) * 8, end = (g->sea / 5) * 8;
    if (y < start || y >= end || end <= start || end > MZ800_SCREEN_H) return y;
    if (g->sof > g->sw * 8 || g->sof % 5) return y;
    int range = end - start;
    int shift = (g->sof / 5) % range;
    return start + (y - start + shift) % range;
}

// MZ-700 40x25 text from CGRAM (VRAM 2000h), codes 3000h, colours 3800h.
// 3-bit GRB colours come out intensified (IGRB 9-15), black stays black.
static void row_mz700(const uint8_t *vram, int y, uint8_t *out) {
    const uint8_t *cg = vram + 0x2000u;
    int row = y >> 3, dy = y & 7;
    for (int col = 0; col < 40; ++col) {
        int k = row * 40 + col;
        uint8_t code = vram[0x3000u + k], attr = vram[0x3800u + k];
        uint8_t fg_code = (attr >> 4) & 7u, bg_code = attr & 7u;
        uint8_t fg = igrb[fg_code ? fg_code + 8u : 0];
        uint8_t bg = igrb[bg_code ? bg_code + 8u : 0];
        uint8_t bits = cg[((attr & 0x80u) ? 0x800u : 0u) + code * 8u + dy];
        for (int dx = 0; dx < 8; ++dx)
            *out++ = (bits >> dx) & 1u ? fg : bg;
    }
}

static void row_mz800(const uint8_t *vram, const mz800_gdg_view_t *g,
                      const uint8_t color[4], int y, uint8_t *out) {
    int line = display_line(g, y);
    if (!(g->dmd & 0x04)) {
        const uint8_t *p1 = vram + line * 40;
        const uint8_t *p2 = p1 + 0x2000u;
        for (int xb = 0; xb < 40; ++xb) {
            uint8_t a = p1[xb], b = p2[xb];
            for (int bit = 0; bit < 8; ++bit)
                *out++ = color[((a >> bit) & 1u) | (((b >> bit) & 1u) << 1)];
        }
    } else {
        const uint8_t *p = vram + line * 80;
        for (int xb = 0; xb < 80; ++xb) {
            uint8_t a = p[xb];
            for (int pair = 0; pair < 8; pair += 2)
                *out++ = color[((a >> pair) & 3u) ? 1 : 0];
        }
    }
}

static void mz800_capture(void *dst) { (void)dst; }

// Rows go through video_row_begin/end so the cassette overlay (top border
// rows) is composed before the row reaches the live framebuffer.
static void mz800_render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    (void)snapshot;
    static uint8_t scratch[FB_W];
    const uint8_t *vram = mz800_vram();
    if (!vram) return;
    mz800_gdg_view_t g;
    mz800_gdg_view(&g);
    int mz700 = (g.dmd & 0x08) != 0;
    uint8_t color[4];
    for (int i = 0; i < 4; ++i) color[i] = igrb[g.palette[i] & 15u];
    uint8_t border = mz700 ? igrb[0] : igrb[g.border & 15u];
    current_border = border;

    for (int y = 0; y < FB_H; ++y) {
        uint8_t *live = fb + (size_t)y * pitch;
        uint8_t *row = video_row_begin((unsigned)y, live, scratch);
        int cy = y - SCREEN_Y0;
        if (cy < 0 || cy >= MZ800_SCREEN_H) memset(row, border, FB_W);
        else if (mz700) row_mz700(vram, cy, row);
        else row_mz800(vram, &g, color, cy, row);
        video_row_end((unsigned)y, live, row, FB_W);
    }
}

static uint8_t mz800_border_color(void) { return current_border; }

const video_source_t mz800_video_source = {
    .name = "MZ-800 GDG 320x200",
    .width = FB_W,
    .height = FB_H,
    .snapshot_size = 1,
    .snapshot_slots = 1,
    .capture = mz800_capture,
    .render = mz800_render,
    .border_color = mz800_border_color,
};
