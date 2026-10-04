#include "../../src/devices/tms9918.h"
#include "../../src/devices/tms9918_hdmi_palette.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

// Independent expected Circle RGBA words, indexed by the VDP colour number.
static const uint32_t expected[16] = {
    0xFF000000u, 0xFF000000u, 0xFF42C821u, 0xFF78DC5Eu,
    0xFFED5554u, 0xFFFC767Du, 0xFF4D52D4u, 0xFFF5EB42u,
    0xFF5455FCu, 0xFF7879FFu, 0xFF54C1D4u, 0xFF80CEE6u,
    0xFF3BB021u, 0xFFBA5BC9u, 0xFFCCCCCCu, 0xFFFFFFFFu
};

int main(void) {
    assert(video_border_color() == 0);
    assert(video_init(&tms9918_video_source));
    assert(video_border_color() == 0); // VDP not bound yet.
    uint32_t hdmi[256] = { 0 };
    for (unsigned color = 0; color < 16; ++color)
        hdmi[TMS9918_HDMI_INDEX(color)] = tms9918_hdmi_rgba(color);

    tms9918_t v;
    tms9918_video_bind(&v);
    uint8_t pixels[VDP_SCREEN_W];
    for (unsigned color = 0; color < 16; ++color) {
        // Exercise the real renderer, rather than checking only palette data.
        // Blank display and border must both preserve the backdrop colour.
        vdp_reset(&v);
        v.regs[7] = (uint8_t)color;
        assert(video_border_color() == TMS9918_HDMI_INDEX(color));
        vdp_render_screen_line_rgb222(&v, VDP_BORDER_Y, pixels);
        assert(pixels[0] == 0xE0u + color);
        assert(pixels[VDP_BORDER_X] == 0xE0u + color);
        assert(hdmi[pixels[VDP_BORDER_X]] == expected[color]);

        if (!color) continue;  // Sprite colour zero is transparent.
        vdp_reset(&v);
        v.regs[1] = 0x40;      // Graphics I, display on, 8x8 sprites.
        v.regs[5] = 0x36;      // Sprite attribute table at 0x1B00.
        v.regs[6] = 2;         // Sprite pattern table at 0x1000.
        v.vram[0x1B00] = 0;    // First sprite begins at y=1.
        v.vram[0x1B01] = 10;
        v.vram[0x1B03] = (uint8_t)color;
        v.vram[0x1B04] = 0xD0; // End of sprite list.
        memset(v.vram + 0x1000, 0xFF, 8);
        vdp_begin_frame(&v);
        vdp_render_screen_line_rgb222(&v, VDP_BORDER_Y + 1, pixels);
        assert(hdmi[pixels[VDP_BORDER_X + 10]] == expected[color]);
    }
    v.regs[7] = 0xAB;
    assert(video_border_color() == TMS9918_HDMI_INDEX(11));
    tms9918_video_bind(NULL);
    assert(video_border_color() == 0);
    video_source_t no_border = tms9918_video_source;
    no_border.border_color = NULL;
    assert(video_init(&no_border));
    assert(video_border_color() == 0);
    puts("PASS: all 16 HDMI VDP colors, backdrops, borders, sprites and border-source API");
    return 0;
}
