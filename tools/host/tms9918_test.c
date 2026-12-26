// TMS9918A behaviour: Graphics II table masks (incl. the TMS99xx pattern
// mask quirk), undocumented mode combinations, sprite status flags shared
// between the renderer and the CPU side, and the control port's first byte.
// Includes the real VDP so the test can look at its internal state.
#include "../../src/devices/tms9918.c"
#include <assert.h>
#include <stdio.h>

static tms9918_t vdp;
static uint8_t line[VDP_WIDTH];

static void reg(uint8_t index, uint8_t value) { vdp_set_register(&vdp, index, value); }
static void poke(uint16_t address, uint8_t value) { vdp.vram[address & 0x3FFF] = value; }

static void render(int y) {
    vdp_begin_frame(&vdp);
    vdp_render_line(&vdp, y, line);
    vdp_end_frame(&vdp);
}

// Graphics II, name table 0x3800, pattern 0x0000, colour 0x2000, all
// names 0, sprites off (Y = 0xD0 at SAT 0x3B00).
static void graphics2_setup(uint8_t r3, uint8_t r4) {
    vdp_reset(&vdp);
    reg(0, 0x02);
    reg(1, 0x40);
    reg(2, 0x0E);
    reg(3, r3);
    reg(4, r4);
    reg(5, 0x76);
    reg(7, 0x01);
    poke(0x3B00, 0xD0);
    // Third 0, character 0, row 0: pattern 0xAA, colours 4 on 14.
    poke(0x0000, 0xAA); poke(0x2000, 0x4E);
    // Third 1 (character 256): pattern 0xFF, colours 15 on 1.
    poke(0x0800, 0xFF); poke(0x2800, 0xF1);
}

static void test_graphics2_masks(void) {
    // Full masks: line 64 uses the second third's tables.
    graphics2_setup(0xFF, 0x03);
    render(64);
    assert(line[0] == 15 && line[1] == 15);
    render(0);
    assert(line[0] == 4 && line[1] == 14);

    // R3 = 0x9F, R4 = 0x00: every third mirrors the first one.
    graphics2_setup(0x9F, 0x00);
    render(64);
    assert(line[0] == 4 && line[1] == 14);
    render(128);
    assert(line[0] == 4 && line[1] == 14);

    // Colour table mirrored, patterns not (R4 = 0x03).
    graphics2_setup(0x9F, 0x03);
    render(64);
    assert(line[0] == 4 && line[1] == 4);   // pattern 0xFF, colours of third 0

    // TMS99xx quirk: the colour mask limits the pattern mask too. R3 =
    // 0x87 masks characters to 0x3F, so character 0x40 uses pattern 0.
    graphics2_setup(0x87, 0x03);
    poke(0x3800, 0x40);
    poke(0x0200, 0xFF);                     // pattern of character 0x40
    poke(0x0000, 0x00);
    poke(0x2000, 0xF4);
    render(0);
    assert(line[0] == 4);                   // background: pattern 0 used
}

static void test_modes(void) {
    vdp_reset(&vdp);
    reg(0, 0x00); reg(1, 0x50);
    assert(vdp_mode(&vdp) == VDP_MODE_TEXT);
    reg(0, 0x02);
    assert(vdp_mode(&vdp) == VDP_MODE_TEXT_BITMAP);
    reg(1, 0x48);
    assert(vdp_mode(&vdp) == VDP_MODE_MULTICOLOR_BITMAP);
    reg(1, 0x58);
    assert(vdp_mode(&vdp) == VDP_MODE_ILLEGAL);
    reg(0, 0x00);
    assert(vdp_mode(&vdp) == VDP_MODE_ILLEGAL);

    // M1+M2: 4 pixels foreground, 2 background, from x = 8.
    reg(7, 0xF4);
    render(0);
    assert(line[0] == 4 && line[7] == 4);
    assert(line[8] == 15 && line[11] == 15 && line[12] == 4 && line[13] == 4);
    assert(line[14] == 15 && line[248] == 4);

    // M1+M3: text whose characters move on by 256 per third of the screen.
    vdp_reset(&vdp);
    reg(0, 0x02); reg(1, 0x50); reg(2, 0x0E); reg(3, 0x7F); reg(4, 0x03);
    reg(7, 0xF4);
    poke(256 * 8, 0x80);                    // character 256, row 0
    render(64);
    assert(line[8] == 15 && line[9] == 4);
    render(0);
    assert(line[8] == 4);                   // character 0 is blank
}

// Five 8x8 sprites on line 10, the first two overlapping.
static void sprites_setup(void) {
    vdp_reset(&vdp);
    reg(1, 0x40);                           // Graphics I, 8x8 sprites
    reg(5, 0x76);                           // SAT 0x3B00
    reg(6, 0x00);                           // sprite patterns 0x0000
    for (int i = 0; i < 8; ++i) poke((uint16_t)i, 0xFF);
    for (int i = 0; i < 5; ++i) {
        uint16_t a = (uint16_t)(0x3B00 + i * 4);
        poke(a, 9);                         // displayed from line 10
        poke((uint16_t)(a + 1), (uint8_t)(i == 1 ? 4 : i * 20));
        poke((uint16_t)(a + 2), 0);
        poke((uint16_t)(a + 3), 15);
    }
    poke(0x3B00 + 5 * 4, 0xD0);
}

static void test_sprite_status(void) {
    sprites_setup();
    vdp_begin_vblank(&vdp);                 // CPU side sets F ...
    render(10);                             // ... renderer latches 5S and C
    assert(vdp.status == 0x80);             // the renderer left F alone
    uint8_t s = vdp_read_status(&vdp);
    assert(s == (0x80 | 0x40 | 0x20 | 4));
    // Flags clear on read; the sprite number stays in bits 0-4.
    s = vdp_read_status(&vdp);
    assert(s == 4);

    // While 5S is latched, the end of a frame does not replace the fifth
    // sprite's number with the last sprite processed (5).
    render(10);
    render(100);
    assert(vdp_read_status(&vdp) == (0x40 | 0x20 | 4));

    // No fifth sprite: bits 0-4 report the last sprite processed (0xD0 at 5).
    poke(0x3B00 + 4 * 4, 0xD0);
    render(10);
    assert(vdp_read_status(&vdp) == (0x20 | 4));
    render(100);                            // no sprites on this line
    assert(vdp_read_status(&vdp) == 4);
}

static void test_control_first_byte(void) {
    vdp_reset(&vdp);
    vdp_set_write_address(&vdp, 0x1234);
    vdp_write_control(&vdp, 0x56);          // first byte only
    assert(vdp.address == 0x1256);
    vdp_write_data(&vdp, 0x99);             // resets the latch, writes there
    assert(vdp.vram[0x1256] == 0x99 && vdp.control_latch == 0);
    vdp_set_register(&vdp, 7, 0x1F);        // register writes still work
    assert(vdp.regs[7] == 0x1F);
}

int main(void) {
    test_graphics2_masks();
    test_modes();
    test_sprite_status();
    test_control_first_byte();
    puts("tms9918_test: ok");
    return 0;
}
