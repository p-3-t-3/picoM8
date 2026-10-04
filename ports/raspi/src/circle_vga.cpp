// vga.h on the Pi: picoM8's 320x256 framebuffer shown over HDMI.
//
// picoM8 scans its framebuffer out with PIO+DMA at SVGA 800x600, scaled
// 2x (or 3x for a 256x192 VDP window) and centred. The same geometry is
// kept here so machines, menus and vga_set_window() behave identically:
//
//   - the machines and the menu draw into a plain 320x256 array in RAM,
//     one byte per pixel in the RGB332 layout of vga_color.h;
//   - the GPU framebuffer is 800x600, 8 bpp, with a palette that maps
//     each RGB332 byte to its 24-bit colour, and is double buffered
//     (virtual height 1200);
//   - a dedicated core (raspim8_vga_scanout_loop) scales the current
//     window into the back buffer, flips on vertical sync and counts
//     frames, which is what vga_frame_count() reports to the menu.
//
// Like the RP2040 DMA, scanout reads the RAM framebuffer while the
// renderer may be writing it; a torn frame is possible, as on the Pico.
#include "circle_vga.h"
#include "devices/tms9918_hdmi_palette.h"

extern "C" {
#include "vga.h"
#include "core/video.h"
}

#include <circle/util.h>

#define OUT_W 800u
#define OUT_H 600u

typedef struct {
    uint16_t x, y, w, h;
    uint8_t scale;
} window_t;

static uint8_t fb[VGA_FB_H][VGA_FB_W] __attribute__((aligned(16)));

static CBcmFrameBuffer *screen;
static volatile window_t machine_window = { 0, 0, VGA_FB_W, VGA_FB_H, 2 };
static volatile int menu_active;
static volatile uint32_t frames;
static vga_scale_t current_scale = VGA_SCALE_FULL;

static const window_t full_window = { 0, 0, VGA_FB_W, VGA_FB_H, 2 };

static int window_valid(const window_t *w) {
    return w->scale >= 1 && w->w && w->h &&
           w->x + w->w <= VGA_FB_W && w->y + w->h <= VGA_FB_H &&
           (unsigned)w->w * w->scale <= OUT_W &&
           (unsigned)w->h * w->scale <= OUT_H;
}

static window_t effective_window(void) {
    if (menu_active) return full_window;
    window_t w;
    w.x = machine_window.x;
    w.y = machine_window.y;
    w.w = machine_window.w;
    w.h = machine_window.h;
    w.scale = machine_window.scale;
    return window_valid(&w) ? w : full_window;
}

static int same_window(const window_t *a, const window_t *b) {
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h &&
           a->scale == b->scale;
}

// The GPU framebuffer is device memory (uncached), so it is written in
// whole aligned 64-bit words from a line composed in cached RAM.
static void put_line(uint8_t *dst, const uint8_t *line) {
    volatile uint64_t *d = (volatile uint64_t *)dst;
    const uint64_t *s = (const uint64_t *)line;
    for (unsigned i = 0; i < OUT_W / 8u; ++i) d[i] = s[i];
}

bool raspim8_vga_attach(CBcmFrameBuffer *frame_buffer) {
    // RGB332 palette: index bits [7:5]=R [4:2]=G [1:0]=B, each channel
    // stretched to 0..255. With PICOM8_VGA_RGB_BITS=8 every VGA_RGB()
    // colour used by picoM8 lands on its nearest entry here.
    for (unsigned i = 0; i < 256; ++i) {
        unsigned r = ((i >> 5) & 7u) * 255u / 7u;
        unsigned g = ((i >> 2) & 7u) * 255u / 7u;
        unsigned b = (i & 3u) * 255u / 3u;
        frame_buffer->SetPalette32((u8)i, r | g << 8 | b << 16 | 0xFFu << 24);
    }
    // The renderer and HDMI backend share the same VDP-index mapping.
    for (unsigned color = 0; color < 16; ++color)
        frame_buffer->SetPalette32(TMS9918_HDMI_INDEX(color),
                                   tms9918_hdmi_rgba(color));
    if (!frame_buffer->Initialize()) return false;
    if (frame_buffer->GetWidth() != OUT_W || frame_buffer->GetHeight() != OUT_H ||
        frame_buffer->GetVirtHeight() < 2 * OUT_H || frame_buffer->GetDepth() != 8)
        return false;
    if (!frame_buffer->UpdatePalette()) return false;
    screen = frame_buffer;
    return true;
}

void raspim8_vga_scanout_loop(void) {
    static uint8_t line[OUT_W] __attribute__((aligned(16)));
    static const uint8_t black[OUT_W] __attribute__((aligned(16))) = { 0 };

    const unsigned pitch = screen->GetPitch();
    uint8_t *const base = (uint8_t *)(uintptr_t)screen->GetBuffer();

    // Track geometry and border colour separately for each display buffer.
    window_t drawn[2] = { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } };
    uint8_t drawn_border[2] = { 0, 0 };
    unsigned front = 0;

    memset(line, 0, sizeof line);
    for (unsigned y = 0; y < 2 * OUT_H; ++y) put_line(base + y * pitch, black);

    for (;;) {
        const unsigned back = front ^ 1u;
        uint8_t *dst = base + back * OUT_H * pitch;
        const window_t win = effective_window();
        const uint8_t border = menu_active ? 0 : video_border_color();
        const unsigned out_w = (unsigned)win.w * win.scale;
        const unsigned out_h = (unsigned)win.h * win.scale;
        const unsigned ox = (OUT_W - out_w) / 2u;
        const unsigned oy = (OUT_H - out_h) / 2u;

        // Side margins are part of every scaled row, even when neither
        // geometry nor colour changed since the previous display buffer.
        memset(line, border, sizeof line);
        if (!same_window(&drawn[back], &win) || drawn_border[back] != border) {
            for (unsigned y = 0; y < oy; ++y) put_line(dst + y * pitch, line);
            for (unsigned y = oy + out_h; y < OUT_H; ++y)
                put_line(dst + y * pitch, line);
            drawn[back] = win;
            drawn_border[back] = border;
        }

        for (unsigned sy = 0; sy < win.h; ++sy) {
            const uint8_t *src = &fb[win.y + sy][win.x];
            uint8_t *out = line + ox;
            if (win.scale == 2) {
                for (unsigned x = 0; x < win.w; ++x, out += 2)
                    out[0] = out[1] = src[x];
            } else {
                for (unsigned x = 0; x < win.w; ++x)
                    for (unsigned k = 0; k < win.scale; ++k) *out++ = src[x];
            }
            uint8_t *row = dst + (oy + sy * win.scale) * pitch;
            for (unsigned k = 0; k < win.scale; ++k, row += pitch)
                put_line(row, line);
        }

        screen->SetVirtualOffset(0, back * OUT_H);
        screen->WaitForVerticalSync();
        front = back;
        frames = frames + 1;
    }
}

// ---------------------------------------------------------------------
// vga.h
// ---------------------------------------------------------------------
void vga_init(vga_scale_t scale) {
    current_scale = scale;
    memset(fb, 0, sizeof fb);
}

void vga_set_scale(vga_scale_t scale) { current_scale = scale; }
vga_scale_t vga_get_scale(void) { return current_scale; }

void vga_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    uint8_t scale) {
    // Remembered even while the menu is up; applied when it closes.
    machine_window.x = x;
    machine_window.y = y;
    machine_window.w = w;
    machine_window.h = h;
    machine_window.scale = scale;
}

void vga_menu_view(int active) { menu_active = active; }

// Nothing to protect on the Pi: no flash writes, no PIO phase to resync.
void vga_suspend(void) {}
void vga_resume(void) {}
void vga_resync(void) {}

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }

void vga_clear(uint8_t color) { memset(fb, color, sizeof fb); }

uint32_t vga_frame_count(void) { return frames; }
