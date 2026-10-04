#include "../../ports/raspi/src/circle_vga.h"
extern "C" {
#include "../../src/platform/vga.h"
}
#include <cassert>
#include <cstdio>

static uint8_t current_border;
extern "C" uint8_t video_border_color(void) { return current_border; }

struct FrameCase {
    unsigned x, y, w, h, scale;
    uint8_t border;
    bool menu;
};

static const FrameCase cases[] = {
    {32, 32, 256, 192, 3, 0xE4, false},
    {32, 32, 256, 192, 3, 0xEB, false}, // Change colour without changing geometry.
    {32, 32, 256, 192, 3, 0xEB, false}, // Other back buffer must also refresh.
    {0, 0, 320, 256, 2, 0xEB, false},
    {0, 0, 320, 256, 2, 0xEB, false},
    {0, 0, 320, 256, 2, 0xEB, true},  // Menu margins stay black.
    {0, 0, 320, 256, 2, 0xEB, true},
    {0, 0, 320, 256, 2, 0xEB, false}, // Closing menu restores the border.
    {32, 32, 256, 192, 2, 0xE2, false},
    {32, 32, 256, 192, 3, 0xE2, false},
    {32, 32, 256, 192, 3, 0xE2, false},
    {0, 0, 320, 256, 2, 0, false},    // Machines without a border stay black.
    {0, 0, 320, 256, 2, 0, false},
};
static unsigned frame;
struct ScanoutFinished {};

static void select_frame(void) {
    const FrameCase &c = cases[frame];
    current_border = c.border;
    vga_set_window(c.x, c.y, c.w, c.h, c.scale);
    vga_menu_view(c.menu);
}

static void check_frame(CBcmFrameBuffer *display) {
    const FrameCase &c = cases[frame];
    const unsigned x0 = c.menu ? 0 : c.x;
    const unsigned y0 = c.menu ? 0 : c.y;
    const unsigned w = c.menu ? 320 : c.w;
    const unsigned h = c.menu ? 256 : c.h;
    const unsigned scale = c.menu ? 2 : c.scale;
    const unsigned ox = (800 - w * scale) / 2;
    const unsigned oy = (600 - h * scale) / 2;
    const uint8_t border = c.menu ? 0 : c.border;
    const uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    assert(display->offset_y == ((frame + 1) % 2) * 600);
    for (unsigned y = 0; y < 600; ++y) {
        const uint8_t *row = display->pixels.data() +
                             (display->offset_y + y) * display->pitch;
        for (unsigned x = 0; x < 800; ++x) {
            const bool inside = x >= ox && x < ox + w * scale &&
                                y >= oy && y < oy + h * scale;
            const uint8_t expected = inside ?
                source[y0 + (y - oy) / scale][x0 + (x - ox) / scale] : border;
            assert(row[x] == expected);
        }
        for (unsigned x = 800; x < display->pitch; ++x) assert(row[x] == 0xA5);
    }
    if (++frame == sizeof cases / sizeof cases[0]) throw ScanoutFinished{};
    select_frame();
}

int main(void) {
    static CBcmFrameBuffer display;
    assert(raspim8_vga_attach(&display));
    vga_init(VGA_SCALE_FULL);
    uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    for (unsigned y = 0; y < VGA_FB_H; ++y)
        for (unsigned x = 0; x < VGA_FB_W; ++x)
            source[y][x] = (uint8_t)(16 + (x + 3 * y) % 64);
    select_frame();
    display.on_vsync = check_frame;
    try { raspim8_vga_scanout_loop(); }
    catch (const ScanoutFinished &) {}
    assert(frame == sizeof cases / sizeof cases[0]);
    puts("PASS: HDMI 2x/3x borders, colour changes, double buffers and menu transitions");
}
