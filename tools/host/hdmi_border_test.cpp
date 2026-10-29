#include "../../ports/raspi/src/circle_vga.h"
extern "C" {
#include "../../src/platform/vga.h"
}
#include <cassert>
#include <cstdio>
#include <cstring>

static uint8_t current_border;
extern "C" uint8_t video_border_color(void) { return current_border; }

struct FrameCase {
    unsigned x, y, w, h, scale;
    uint8_t border;
    bool menu, scanlines;
};

static const FrameCase cases[] = {
    {32, 32, 256, 192, 4, VGA_RGB4(3,1,0), false, false},
    {32, 32, 256, 192, 4, VGA_RGB4(3,2,1), false, false}, // Colour change.
    {32, 32, 256, 192, 4, VGA_RGB4(3,2,1), false, false}, // Other buffer.
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, false},
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, true},
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, true},
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, false}, // Both buffers restored.
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, false},
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), true, true},  // Unfiltered menu.
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), true, true},
    {0, 0, 320, 256, 3, VGA_RGB4(3,2,1), false, true}, // Close restores filtering.
    {32, 32, 256, 192, 4, VGA_RGB4(3,1,0), false, true},
    {32, 32, 256, 192, 4, VGA_RGB4(3,1,0), false, true},
    {32, 32, 256, 192, 4, VGA_RGB4(3,1,0), false, false},
    {32, 32, 256, 192, 4, VGA_RGB4(3,1,0), false, false},
    {32, 32, 256, 192, 3, VGA_RGB4(2,1,0), false, false}, // Vertical borders.
    {32, 32, 256, 192, 3, VGA_RGB4(2,1,0), false, true},
    {32, 32, 256, 192, 3, VGA_RGB4(2,1,0), false, true},
    {32, 32, 256, 192, 4, VGA_RGB4(2,1,0), true, true},  // Zoom saved during menu.
    {32, 32, 256, 192, 4, VGA_RGB4(2,1,0), false, true},
    {0, 0, 320, 256, 3, 0, false, true}, // Monochrome machines' black border.
    {0, 0, 320, 256, 3, 0, false, false},
    {0, 0, 320, 256, 3, 0, false, false},
};
static unsigned frame;
struct ScanoutFinished {};

static void select_frame(void) {
    const FrameCase &c = cases[frame];
    current_border = c.border;
    vga_set_window(c.x, c.y, c.w, c.h, c.scale);
    // Rejected view requests must preserve the current machine's geometry.
    vga_set_window(0, 0, 320, 256, 4); // Too large for XGA.
    vga_set_window(0, 0, 0, 256, 3);
    vga_set_window(319, 0, 4, 256, 3);
    vga_set_window(0, 0, 320, 256, 2); // The XGA API uses 3x/4x.
    vga_menu_view(c.menu);
    vga_set_scanlines(c.scanlines);
    assert(vga_get_scanlines() == c.scanlines);
}

static void check_frame(CBcmFrameBuffer *display) {
    const FrameCase &c = cases[frame];
    const unsigned x0 = c.menu ? 0 : c.x;
    const unsigned y0 = c.menu ? 0 : c.y;
    const unsigned w = c.menu ? 320 : c.w;
    const unsigned h = c.menu ? 256 : c.h;
    const unsigned scale = c.menu ? 3 : c.scale;
    const unsigned ox = (1024 - w * scale) / 2;
    const unsigned oy = (768 - h * scale) / 2;
    const uint8_t border = c.menu ? 0 : c.border;
    const uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    assert(display->offset_y == ((frame + 1) % 2) * 768);
    for (unsigned y = 0; y < 768; ++y) {
        const uint8_t *row = display->pixels.data() +
                             (display->offset_y + y) * display->pitch;
        for (unsigned x = 0; x < 1024; ++x) {
            const bool inside = x >= ox && x < ox + w * scale &&
                                y >= oy && y < oy + h * scale;
            const bool blank = c.scanlines && !c.menu && y >= oy && y < oy + h * scale
                               && (y - oy) % scale == scale - 1;
            const uint8_t expected = blank ? 0 : inside ?
                source[y0 + (y - oy) / scale][x0 + (x - ox) / scale] : border;
            assert(row[x] == expected);
        }
        for (unsigned x = 1024; x < display->pitch; ++x) assert(row[x] == 0xA5);
    }
    if (++frame == sizeof cases / sizeof cases[0]) throw ScanoutFinished{};
    select_frame();
}

int main(void) {
    static CBcmFrameBuffer display;
    assert(raspim8_vga_attach(&display));
    vga_init(VGA_SCALE_FULL);
    assert(!vga_get_scanlines());
    uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    for (unsigned y = 0; y < VGA_FB_H; ++y)
        for (unsigned x = 0; x < VGA_FB_W; ++x)
            source[y][x] = VGA_RGB4((x + y) % 4, (x / 4) % 4, (y / 4) % 4);
    std::array<uint8_t, VGA_FB_W * VGA_FB_H> original;
    std::memcpy(original.data(), source, original.size());
    select_frame();
    display.on_vsync = check_frame;
    try { raspim8_vga_scanout_loop(); }
    catch (const ScanoutFinished &) {}
    assert(frame == sizeof cases / sizeof cases[0]);
    assert(!std::memcmp(original.data(), source, original.size()));
    printf("PASS: Pi RGB%u XGA 3x/4x borders, scanlines, colour changes, double buffers and unfiltered menus\n",
           PICOM8_VGA_RGB_BITS);
}
