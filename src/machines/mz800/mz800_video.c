// mz800_video.c — GDG picture on the picoM8 framebuffer (Core 1).
// ---------------------------------------------------------------------
// Like the TMS9918A path, the renderer reads the LIVE VRAM: a 16 kB
// snapshot would not fit beside the framebuffer and machine_ram. The
// pipeline only signals "new frame".
//
// The 320x200 canvas sits in the middle of the 320x256 framebuffer with
// 28 border rows above and below (MZ-800: CF06 border colour, MZ-700:
// black).
//
// 640x200 has two paths. Where the platform supports a wide scanout (Pico
// XGA, pixel pairs of 2 + 1 screen pixels), the frame render draws only the border rows and the scanout
// interrupt asks mz800_wide_line() for every row: picture rows come from the
// live VRAM at 640 pixels, border rows (with the cassette overlay) are
// doubled from the framebuffer. Elsewhere 640x200 is squeezed into 320
// pixels: neighbouring pixels are ORed so hi-res text stays readable.
#include "mz800.h"
#include "../../core/picom8_sections.h"
#include "../../platform/vga_color.h"

#include <string.h>

#define FB_W        320
#define FB_H        256
#define SCREEN_Y0   ((FB_H - MZ800_SCREEN_H) / 2)      // 28
// The wide line source runs in the scanout interrupt: SRAM overlay.
#define FN_WIDE(name) __attribute__((noinline)) PICOM8_Z80_FUNC(name)

// GDG IGRB output: 0-7 dark shades (7 = light grey), 8 dark grey,
// 9-15 the intensified colours.
// In SRAM with the Z80 overlay: the wide scanout interrupt reads it.
#if PICOM8_VGA_RGB_BITS >= 8
// Calibrated against real hardware by mz800emu (webulator RGBI table).
static const uint8_t PICOM8_Z80_DATA igrb[16] = {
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
static const uint8_t PICOM8_Z80_DATA igrb[16] = {
    VGA_RGB4(0, 0, 0), VGA_RGB4(0, 0, 2), VGA_RGB4(2, 0, 0), VGA_RGB4(2, 0, 2),
    VGA_RGB4(0, 2, 0), VGA_RGB4(0, 2, 2), VGA_RGB4(2, 2, 0), VGA_RGB4(2, 2, 2),
    VGA_RGB4(1, 1, 1), VGA_RGB4(1, 1, 3), VGA_RGB4(3, 1, 1), VGA_RGB4(3, 1, 3),
    VGA_RGB4(1, 3, 1), VGA_RGB4(1, 3, 3), VGA_RGB4(3, 3, 1), VGA_RGB4(3, 3, 3),
};
#endif

static uint8_t current_border;
static volatile uint8_t wide_frame;      // the last frame wants 640-pixel rows
static uint8_t *wide_fb;                 // framebuffer of the last render
static unsigned wide_pitch;

// Hardware scroll (gdg.js displayLine): SSA/SEA in 8-line blocks,
// SOF in 1/5-line units.
static inline __attribute__((always_inline)) int display_line(const mz800_gdg_view_t *g, int y) {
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
    int wide = !mz700 && (g.dmd & 0x04) && video_wide_supported() && pitch >= FB_W;
    wide_fb = fb;
    wide_pitch = pitch;
    wide_frame = (uint8_t)wide;
    uint8_t color[4];
    for (int i = 0; i < 4; ++i) color[i] = igrb[g.palette[i] & 15u];
    uint8_t border = mz700 ? igrb[0] : igrb[g.border & 15u];
    current_border = border;

    for (int y = 0; y < FB_H; ++y) {
        uint8_t *live = fb + (size_t)y * pitch;
        uint8_t *row = video_row_begin((unsigned)y, live, scratch);
        int cy = y - SCREEN_Y0;
        // Wide: picture rows come from mz800_wide_line(); the first four
        // hold its two line buffers.
        if (wide && cy >= 0 && cy < MZ800_SCREEN_H) continue;
        if (cy < 0 || cy >= MZ800_SCREEN_H) memset(row, border, FB_W);
        else if (mz700) row_mz700(vram, cy, row);
        else row_mz800(vram, &g, color, cy, row);
        video_row_end((unsigned)y, live, row, FB_W);
    }
}

static uint8_t mz800_border_color(void) { return current_border; }

static int mz800_wide(void) { return wide_frame; }

// Byte mask per 4-bit pixel group (bit 0 -> byte 0).
static const uint32_t PICOM8_Z80_DATA nibble_bytes[16] = {
    0x00000000u, 0x000000ffu, 0x0000ff00u, 0x0000ffffu,
    0x00ff0000u, 0x00ff00ffu, 0x00ffff00u, 0x00ffffffu,
    0xff000000u, 0xff0000ffu, 0xff00ff00u, 0xff00ffffu,
    0xffff0000u, 0xffff00ffu, 0xffffff00u, 0xffffffffu,
};

// Scanout interrupt (Core 1, SRAM): 640 pixels of framebuffer row `row`.
// Row parity picks one of two buffers in the unused picture rows 28-31.
static const uint8_t *FN_WIDE(mz800_wide_line)(unsigned row) {
    uint8_t *out = wide_fb + (size_t)(SCREEN_Y0 + 2u * (row & 1u)) * wide_pitch;
    int cy = (int)row - SCREEN_Y0;
    const uint8_t *vram = mz800_vram();
    if (cy < 0 || cy >= MZ800_SCREEN_H || !vram) {
        // Border (and cassette overlay) rows: double each framebuffer pixel,
        // four at a time (pitch and rows are word aligned).
        const uint32_t *src = (const uint32_t *)(wide_fb + (size_t)row * wide_pitch);
        uint32_t *dst = (uint32_t *)out;
        for (int x = 0; x < FB_W / 4; ++x) {
            uint32_t w = src[x];
            uint32_t lo = (w & 0xffu) | (w & 0xff00u) << 8;
            uint32_t hi = (w >> 16 & 0xffu) | (w >> 8 & 0xff0000u);
            *dst++ = lo | lo << 8;
            *dst++ = hi | hi << 8;
        }
        return out;
    }
    mz800_gdg_view_t g;
    mz800_gdg_view(&g);
    // One plane, 1 bit per pixel, bit 0 leftmost; colours palette 0 and 1.
    // Four pixels: colour 0 everywhere, flipped to colour 1 where bits are set.
    uint32_t c0 = 0x01010101u * igrb[g.palette[0] & 15u];
    uint32_t flip = c0 ^ (0x01010101u * igrb[g.palette[1] & 15u]);
    const uint8_t *p = vram + display_line(&g, cy) * 80;
    uint32_t *dst = (uint32_t *)out;
    for (int xb = 0; xb < 80; ++xb) {
        uint8_t a = p[xb];
        *dst++ = c0 ^ (flip & nibble_bytes[a & 15u]);
        *dst++ = c0 ^ (flip & nibble_bytes[a >> 4]);
    }
    return out;
}

const video_source_t mz800_video_source = {
    .name = "MZ-800 GDG 320x200",
    .width = FB_W,
    .height = FB_H,
    .snapshot_size = 1,
    .snapshot_slots = 1,
    .capture = mz800_capture,
    .render = mz800_render,
    .border_color = mz800_border_color,
    .wide = mz800_wide,
    .wide_line = mz800_wide_line,
};
