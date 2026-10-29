#include "../../ports/raspi/src/circle_vga.h"
#include "../../src/platform/vga.h"
#include "../../src/devices/tms9918.h"
#include <cassert>
#include <cstdio>

extern "C" uint8_t video_border_color(void) { return 0; }
static unsigned checked_frames;
struct ScanoutFinished {};

static void check_frame(CBcmFrameBuffer *display) {
    uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    for (unsigned y = 0; y < 768; ++y) {
        for (unsigned x = 0; x < display->pitch; ++x) {
            uint8_t expected = 0;
            if (x >= 1024) expected = 0xA5; // stride padding is not video
            else if (x >= 32 && x < 992)
                expected = source[y / 3][(x - 32) / 3];
            assert(display->pixels[(display->offset_y + y) * display->pitch + x]
                   == expected);
        }
    }
    if (++checked_frames == 3) throw ScanoutFinished{};
}

int main(void) {
    static CBcmFrameBuffer display;
    assert(raspim8_vga_attach(&display));
    for (unsigned code = 0; code < 64; ++code) {
        unsigned r = ((code >> 4) & 3) * 85;
        unsigned g = ((code >> 2) & 3) * 85;
        unsigned b = (code & 3) * 85;
        assert(display.palette[code] == (0xFF000000u | r | (g << 8) | (b << 16)));
        // DPI sends the top two display bits to the physical resistor DAC.
        assert((((display.palette[code] >> 6) & 3) << 4 |
                ((display.palette[code] >> 14) & 3) << 2 |
                ((display.palette[code] >> 22) & 3)) == code);
    }

    // The Pi VGA build must use the main Pico RGB222 palette, not the
    // dedicated HDMI indices or the side-board's RGB332 quantization.
    static const uint8_t pico_palette[16] = {
        0x00, 0x00, 0x09, 0x1D, 0x17, 0x27, 0x25, 0x1F,
        0x35, 0x3A, 0x29, 0x3E, 0x09, 0x26, 0x2A, 0x3F
    };
    static tms9918_t vdp;
    uint8_t line[320];
    vdp_reset(&vdp);
    for (unsigned color = 0; color < 16; ++color) {
        assert(vdp_palette_rgb222[color] == pico_palette[color]);
        vdp.regs[7] = color;
        vdp_render_screen_line_rgb222(&vdp, 0, line);
        assert(line[0] == pico_palette[color]);
    }

    vga_init(VGA_SCALE_FULL);
    assert(!vga_get_scanlines());
    vga_set_scanlines(1); // Diagnostic/menu views must bypass this preference.
    raspim8_vga_test_pattern();
    uint8_t (*source)[VGA_FB_W] = vga_framebuffer();
    static const uint8_t bars[8] = { 63, 60, 15, 12, 51, 48, 3, 0 };
    for (unsigned i = 0; i < 8; ++i) assert(source[40][20 + i * 40] == bars[i]);
    for (unsigned code = 0; code < 64; ++code)
        assert(source[100 + (code / 8) * 8][20 + (code % 8) * 40] == code);
    for (unsigned level = 0; level < 4; ++level) {
        unsigned x = 40 + level * 80;
        assert(source[168][x] == VGA_RGB4(level, level, level));
        assert(source[184][x] == VGA_RGB4(level, 0, 0));
        assert(source[200][x] == VGA_RGB4(0, level, 0));
        assert(source[216][x] == VGA_RGB4(0, 0, level));
    }
    assert(source[228][4] == 0 && source[228][8] == 63);
    for (unsigned x = 0; x < VGA_FB_W; ++x)
        assert(source[0][x] == 63 && source[VGA_FB_H - 1][x] == 63);
    for (unsigned y = 0; y < VGA_FB_H; ++y)
        for (unsigned x = 0; x < VGA_FB_W; ++x) assert(source[y][x] < 64);

    display.on_vsync = check_frame;
    try { raspim8_vga_scanout_loop(); }
    catch (const ScanoutFinished &) {}
    assert(checked_frames == 3);
    puts("PASS: RGB222 palette, Pico VDP colours, unfiltered test pattern and double-buffered XGA geometry");
}
