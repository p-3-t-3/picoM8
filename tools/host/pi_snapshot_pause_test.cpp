#include "../../ports/raspi/src/circle_vga.h"
#include "vga.h"
#include <cassert>
#include <cstring>
#include <cstdio>

extern "C" uint8_t video_border_color(void) { return 0; }
static unsigned stage;
static std::array<uint8_t, CBcmFrameBuffer::pitch * 768 * 2> held;
struct Finished {};
static void vsync(CBcmFrameBuffer *display) {
    if (stage == 0) {
        vga_suspend();
        held = display->pixels;
        // Snapshot loading borrows the first 64 KB for arbitrary RAM bytes.
        memset(&vga_framebuffer()[0][0], 0x7C, 65536);
        ++stage;
    } else if (stage == 1) {
        assert(held == display->pixels); // No scanout touched borrowed memory.
        assert(vga_frame_count() == 1);
        memset(&vga_framebuffer()[0][0], 0x15, VGA_FB_W * VGA_FB_H);
        vga_resume();
        ++stage;
    } else {
        for (unsigned y = 0; y < 768; ++y) {
            const uint8_t *row = display->pixels.data() + (display->offset_y + y) * display->pitch;
            for (unsigned x = 0; x < 1024; ++x)
                assert(row[x] == (x >= 32 && x < 992 ? 0x15 : 0));
            for (unsigned x = 1024; x < display->pitch; ++x) assert(row[x] == 0xA5);
        }
        ++stage;
        throw Finished{};
    }
}
int main(void) {
    static CBcmFrameBuffer display;
    assert(raspim8_vga_attach(&display));
    vga_init(VGA_SCALE_FULL);
    memset(&vga_framebuffer()[0][0], 0x2A, VGA_FB_W * VGA_FB_H);
    display.on_vsync = vsync;
    try { raspim8_vga_scanout_loop(); } catch (const Finished &) {}
    assert(stage == 3);
    puts("PASS: Pi freezes the GPU frame while snapshot staging borrows RAM, then resumes clean XGA output");
}
