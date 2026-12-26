// =====================================================================
// tms9918.c — TMS9918A, řádkový renderer (viz tms9918.h).
// Derived from TMS9918.js. Graphics II table masks and the undocumented
// mode combinations follow MAME's tms9928a.
// =====================================================================

#include "tms9918.h"
#include "../core/hot_sections.h"
#include "vga_color.h"
#include "tms9918_hdmi_palette.h"
#include <string.h>

// Paleta TMS9918A ve 24 bitech (shodná s TMS9918.js):
//   0 transparent   1 černá         2 (33,200,66)   3 (94,220,120)
//   4 (84,85,237)   5 (125,118,252) 6 (212,82,77)   7 (66,235,245)
//   8 (252,85,84)   9 (255,121,120) 10 (212,193,84) 11 (230,206,128)
//  12 (33,176,59)  13 (201,91,186) 14 (204,204,204) 15 bílá
//
// Na desce s 2 bity na kanál se několik referenčních barev kvantizuje na
// stejný bod. Hodnoty níže proto používají nejbližší úrovně s drobným
// odstupem, aby zůstaly rozlišitelné hlavně dvojice 2/3 a 10/11.
#if defined(RASPIM8) && RASPIM8 && PICOM8_VGA_RGB_BITS >= 8
// HDMI uses dedicated framebuffer indices so the TMS9918 reference colours
// are not quantized through RGB222 or RGB332.
const uint8_t vdp_palette_rgb222[16] = {
    TMS9918_HDMI_INDEX(0),  TMS9918_HDMI_INDEX(1),
    TMS9918_HDMI_INDEX(2),  TMS9918_HDMI_INDEX(3),
    TMS9918_HDMI_INDEX(4),  TMS9918_HDMI_INDEX(5),
    TMS9918_HDMI_INDEX(6),  TMS9918_HDMI_INDEX(7),
    TMS9918_HDMI_INDEX(8),  TMS9918_HDMI_INDEX(9),
    TMS9918_HDMI_INDEX(10), TMS9918_HDMI_INDEX(11),
    TMS9918_HDMI_INDEX(12), TMS9918_HDMI_INDEX(13),
    TMS9918_HDMI_INDEX(14), TMS9918_HDMI_INDEX(15)
};
#elif PICOM8_VGA_RGB_BITS >= 8
const uint8_t vdp_palette_rgb222[16] = {
    VGA_RGB(  0,   0,   0), VGA_RGB(  0,   0,   0),
    VGA_RGB( 33, 200,  66), VGA_RGB( 94, 220, 120),
    VGA_RGB( 84,  85, 237), VGA_RGB(125, 118, 252),
    VGA_RGB(212,  82,  77), VGA_RGB( 66, 235, 245),
    VGA_RGB(252,  85,  84), VGA_RGB(255, 121, 120),
    VGA_RGB(212, 193,  84), VGA_RGB(230, 206, 128),
    VGA_RGB( 33, 176,  59), VGA_RGB(201,  91, 186),
    VGA_RGB(204, 204, 204), VGA_RGB(255, 255, 255)
};
#else
// Preserve red/yellow hue on RGB222: light red = (255,170,170),
// light yellow = (255,255,170). Independent channel rounding made the
// old light-yellow entry pink; keep the two reds distinguishable.
const uint8_t vdp_palette_rgb222[16] = {
    0x00, 0x00, 0x09, 0x1D, 0x17, 0x27, 0x25, 0x1F,
    0x35, 0x3A, 0x29, 0x3E, 0x09, 0x26, 0x2A, 0x3F
};
#endif

// ---------------------------------------------------------------------
// Port interface — přesná kopie writeControl/writeData/readData/
// Status-register read.
// ---------------------------------------------------------------------
void vdp_reset(tms9918_t *v) {
    memset(v->vram, 0, sizeof v->vram);
    memset(v->regs, 0, sizeof v->regs);
    v->status = 0;
    v->address = 0;
    v->control_latch = 0;
    v->control_first = 0;
    v->read_ahead = 0;
    v->sprite_count = 0;
    v->last_sprite_processed = 31;
    v->coll_count = v->coll_ack = 0;
    v->fifth_count = v->fifth_ack = 0;
    v->status_number = 0;
}

void PICOM8_HOT_FUNC(vdp_write_control)(tms9918_t *v, uint8_t value) {
    if (v->control_latch == 0) {
        // The first byte goes into the address low byte at once.
        v->control_first = value;
        v->address = (uint16_t)((v->address & 0x3F00) | value);
        v->control_latch = 1;
        return;
    }
    if (value & 0x80) {
        v->regs[value & 7] = v->control_first;
    } else {
        v->address = (uint16_t)((v->control_first | ((value & 0x3F) << 8))
                                & 0x3FFF);
        if ((value & 0x40) == 0) {
            v->read_ahead = v->vram[v->address];
            v->address = (v->address + 1) & 0x3FFF;
        }
    }
    v->control_latch = 0;
}

void PICOM8_HOT_FUNC(vdp_write_data)(tms9918_t *v, uint8_t value) {
    v->control_latch = 0;
    v->read_ahead = value;
    v->vram[v->address] = value;
    v->address = (v->address + 1) & 0x3FFF;
}

uint8_t PICOM8_HOT_FUNC(vdp_read_data)(tms9918_t *v) {
    v->control_latch = 0;
    uint8_t value = v->read_ahead;
    v->read_ahead = v->vram[v->address];
    v->address = (v->address + 1) & 0x3FFF;
    return value;
}

// Reading clears F, 5S and C; bits 0-4 keep the sprite number.
uint8_t PICOM8_HOT_FUNC(vdp_read_status)(tms9918_t *v) {
    uint8_t coll = v->coll_count, fifth = v->fifth_count;
    uint8_t value = (uint8_t)((v->status & 0x80) |
                              (fifth != v->fifth_ack ? 0x40 : 0) |
                              (coll != v->coll_ack ? 0x20 : 0) |
                              (v->status_number & 0x1F));
    v->coll_ack = coll;
    v->fifth_ack = fifth;
    v->status = 0;
    v->control_latch = 0;
    return value;
}

static inline int fifth_latched(const tms9918_t *v)
    { return v->fifth_count != v->fifth_ack; }
static inline int coll_latched(const tms9918_t *v)
    { return v->coll_count != v->coll_ack; }

void PICOM8_HOT_FUNC(vdp_begin_vblank)(tms9918_t *v) { v->status |= 0x80; }
int  PICOM8_HOT_FUNC(vdp_interrupt_enabled)(const tms9918_t *v) { return (v->regs[1] & 0x20) != 0; }

void vdp_set_register(tms9918_t *v, uint8_t index, uint8_t value) {
    vdp_write_control(v, value);
    vdp_write_control(v, 0x80 | (index & 7));
}

void vdp_set_write_address(tms9918_t *v, uint16_t address) {
    vdp_write_control(v, address & 0xFF);
    vdp_write_control(v, 0x40 | ((address >> 8) & 0x3F));
}

void vdp_write_block(tms9918_t *v, uint16_t address,
                     const uint8_t *data, uint32_t len) {
    vdp_set_write_address(v, address);
    for (uint32_t i = 0; i < len; ++i) vdp_write_data(v, data[i]);
}

// ---------------------------------------------------------------------
// Adresy tabulek a barvy — #nameTableAddress a spol.
// ---------------------------------------------------------------------
// M1 = R1 bit 4, M2 = R1 bit 3, M3 = R0 bit 1.
vdp_mode_t vdp_mode(const tms9918_t *v) {
    int m1 = (v->regs[1] & 0x10) != 0;
    int m2 = (v->regs[1] & 0x08) != 0;
    int m3 = (v->regs[0] & 0x02) != 0;
    if (m1 && m2) return VDP_MODE_ILLEGAL;
    if (m1) return m3 ? VDP_MODE_TEXT_BITMAP : VDP_MODE_TEXT;
    if (m2) return m3 ? VDP_MODE_MULTICOLOR_BITMAP : VDP_MODE_MULTICOLOR;
    return m3 ? VDP_MODE_GRAPHICS_II : VDP_MODE_GRAPHICS_I;
}

// M1 (the text modes) turns sprites off.
static inline int mode_has_sprites(vdp_mode_t m) {
    return m != VDP_MODE_TEXT && m != VDP_MODE_TEXT_BITMAP &&
           m != VDP_MODE_ILLEGAL;
}

static inline uint16_t name_table(const tms9918_t *v)
    { return (uint16_t)((v->regs[2] & 0x0F) << 10); }
static inline uint16_t sat_addr(const tms9918_t *v)
    { return (uint16_t)((v->regs[5] & 0x7F) << 7); }
static inline uint16_t spt_addr(const tms9918_t *v)
    { return (uint16_t)((v->regs[6] & 0x07) << 11); }
// With M3 set (Graphics II and its variants) R3 bit 7 and R4 bit 2 pick
// the table base; the remaining bits become address masks below.
static inline int mode_m3(const tms9918_t *v) { return (v->regs[0] & 0x02) != 0; }
static inline uint16_t color_table(const tms9918_t *v) {
    uint8_t mask = mode_m3(v) ? 0x80 : 0xFF;
    return (uint16_t)((v->regs[3] & mask) << 6);
}
static inline uint16_t pattern_table(const tms9918_t *v) {
    uint8_t mask = mode_m3(v) ? 0x04 : 0x07;
    return (uint16_t)((v->regs[4] & mask) << 11);
}
// Graphics II masks on the 10-bit character number (name + 256 per third).
// R3 bits 6-0 mask the colour table, R4 bits 1-0 the thirds of the pattern
// table. On the TMS99xx parts the colour mask also limits the pattern mask
// (MAME, tms9928a update_table_masks), so R3 = 0x9F, R4 = 0x00 mirrors the
// first third's tables into the other two.
static inline uint16_t color_mask(const tms9918_t *v)
    { return (uint16_t)(((v->regs[3] & 0x7F) << 3) | 7); }
static inline uint16_t pattern_mask(const tms9918_t *v)
    { return (uint16_t)(((v->regs[4] & 0x03) << 8) | (color_mask(v) & 0xFF)); }
static inline uint8_t main_bg(const tms9918_t *v) { return v->regs[7] & 0x0F; }
static inline uint8_t main_fg(const tms9918_t *v) {
    uint8_t c = v->regs[7] >> 4;
    return c == 0 ? main_bg(v) : c;
}
static inline uint8_t resolve(const tms9918_t *v, uint8_t c)
    { return c == 0 ? main_bg(v) : c; }
// ---------------------------------------------------------------------
// parseSprites — dekódování SAT, jednou na snímek
// ---------------------------------------------------------------------
void vdp_begin_frame(tms9918_t *v) {
    uint16_t attr_base = sat_addr(v);
    uint16_t pat_base  = spt_addr(v);
    uint8_t  size      = (v->regs[1] & 0x02) ? 16 : 8;
    uint8_t  magnified = (v->regs[1] & 0x01) ? 1 : 0;
    uint8_t  disp_size = magnified ? (uint8_t)(size * 2) : size;

    v->sprite_count = 0;
    v->last_sprite_processed = 31;

    for (uint8_t index = 0; index < 32; ++index) {
        uint16_t address = (uint16_t)((attr_base + index * 4) & 0x3FFF);
        uint8_t raw_y = v->vram[address];

        if (raw_y == 0xD0) { v->last_sprite_processed = index; break; }

        uint8_t raw_x     = v->vram[(address + 1) & 0x3FFF];
        uint8_t raw_pat   = v->vram[(address + 2) & 0x3FFF];
        uint8_t color_b   = v->vram[(address + 3) & 0x3FFF];

        int y = raw_y + 1;
        if (y >= 0xE1) y -= 0x100;

        uint8_t early   = (color_b & 0x80) != 0;
        uint8_t pattern = (size == 16) ? (uint8_t)(raw_pat & 0xFC) : raw_pat;

        vdp_sprite_t *s = &v->sprites[v->sprite_count++];
        s->index          = index;
        s->x              = (int16_t)(raw_x - (early ? 32 : 0));
        s->y              = (int16_t)y;
        s->pattern_addr   = (uint16_t)((pat_base + pattern * 8) & 0x3FFF);
        s->color          = color_b & 0x0F;
        s->size           = size;
        s->magnified      = magnified;
        s->displayed_size = disp_size;
    }
}

static int sprite_row_collision(const tms9918_t *v, const vdp_sprite_t *s,
                                int scanline, uint8_t *occupied) {
    int scale    = s->magnified ? 2 : 1;
    int source_y = (scanline - s->y) / scale;
    int tile_y   = source_y >> 3;
    int row      = source_y & 7;

    for (int source_x = 0; source_x < s->size; ++source_x) {
        int tile_x = source_x >> 3;
        uint8_t bit = (uint8_t)(0x80 >> (source_x & 7));
        int pat_off = (s->size == 16) ? (tile_x * 2 + tile_y) * 8 : 0;
        uint8_t pat = v->vram[(s->pattern_addr + pat_off + row) & 0x3FFF];

        if ((pat & bit) == 0) continue;

        int x = s->x + source_x * scale;
        for (int dx = 0; dx < scale; ++dx) {
            int i = x + dx + 32;
            if (i < 0 || i >= 352) continue;
            if (occupied[i]) return 1;
            occupied[i] = 1;
        }
    }
    return 0;
}

static void draw_sprite_row(const tms9918_t *v, const vdp_sprite_t *s,
                            int scanline, uint8_t *line) {
    int scale    = s->magnified ? 2 : 1;
    int source_y = (scanline - s->y) / scale;
    int tile_y   = source_y >> 3;
    int row      = source_y & 7;
    uint8_t color = s->color;

    for (int source_x = 0; source_x < s->size; ++source_x) {
        int tile_x = source_x >> 3;
        uint8_t bit = (uint8_t)(0x80 >> (source_x & 7));
        int pat_off = (s->size == 16) ? (tile_x * 2 + tile_y) * 8 : 0;
        uint8_t pat = v->vram[(s->pattern_addr + pat_off + row) & 0x3FFF];

        if ((pat & bit) == 0) continue;

        int x = s->x + source_x * scale;
        for (int dx = 0; dx < scale; ++dx) {
            int screen_x = x + dx;
            if (screen_x >= 0 && screen_x < VDP_WIDTH)
                line[screen_x] = color;   // Sprite color is a direct palette index.
        }
    }
}

// ---------------------------------------------------------------------
// Renderery pozadí — jeden řádek. #renderGraphicsI a spol., jen se
// smyčky přes celé znaky redukují na jediný pixelový řádek y.
// ---------------------------------------------------------------------
static void render_graphics1_line(const tms9918_t *v, int y, uint8_t *out) {
    uint16_t nb = name_table(v);
    uint16_t pb = pattern_table(v);
    uint16_t cb = color_table(v);
    int row = y >> 3, py = y & 7;

    for (int col = 0; col < 32; ++col) {
        uint8_t chr    = v->vram[(nb + row * 32 + col) & 0x3FFF];
        uint8_t colors = v->vram[(cb + (chr >> 3)) & 0x3FFF];
        uint8_t fg = colors >> 4, bg = colors & 0x0F;
        uint8_t pat = v->vram[(pb + chr * 8 + py) & 0x3FFF];
        for (int px = 0; px < 8; ++px)
            out[col * 8 + px] =
                resolve(v, (pat & (0x80 >> px)) ? fg : bg);
    }
}

static void render_graphics2_line(const tms9918_t *v, int y, uint8_t *out) {
    uint16_t nb = name_table(v);
    uint16_t pb = pattern_table(v);
    uint16_t cb = color_table(v);
    uint16_t pmask = pattern_mask(v), cmask = color_mask(v);
    int row = y >> 3, py = y & 7;
    uint16_t third = (uint16_t)((y >> 6) << 8);

    for (int col = 0; col < 32; ++col) {
        uint16_t chr = (uint16_t)(v->vram[(nb + row * 32 + col) & 0x3FFF] + third);
        uint8_t pat    = v->vram[(pb + (chr & pmask) * 8 + py) & 0x3FFF];
        uint8_t colors = v->vram[(cb + (chr & cmask) * 8 + py) & 0x3FFF];
        uint8_t fg = colors >> 4, bg = colors & 0x0F;
        for (int px = 0; px < 8; ++px)
            out[col * 8 + px] =
                resolve(v, (pat & (0x80 >> px)) ? fg : bg);
    }
}

// With M3 (TEXT_BITMAP) the characters are addressed like Graphics II:
// 256 more per third of the screen, through the pattern mask.
static void render_text_line(const tms9918_t *v, int y, uint8_t *out) {
    uint16_t nb = name_table(v);
    uint16_t pb = pattern_table(v);
    uint8_t fg = main_fg(v), bg = main_bg(v);
    int row = y >> 3, py = y & 7;
    int bitmap = mode_m3(v);
    uint16_t pmask = bitmap ? pattern_mask(v) : 0xFF;
    uint16_t third = bitmap ? (uint16_t)((y >> 6) << 8) : 0;

    // Columns 0..7 and 248..255 retain the background color.
    for (int col = 0; col < 40; ++col) {
        uint16_t chr = (uint16_t)(v->vram[(nb + row * 40 + col) & 0x3FFF] + third);
        uint8_t pat = v->vram[(pb + (chr & pmask) * 8 + py) & 0x3FFF];
        for (int px = 0; px < 6; ++px)
            out[8 + col * 6 + px] =
                resolve(v, (pat & (0x80 >> px)) ? fg : bg);
    }
}

// With M3 (MULTICOLOR_BITMAP) the blocks are addressed like Graphics II.
static void render_multicolor_line(const tms9918_t *v, int y, uint8_t *out) {
    uint16_t nb = name_table(v);
    uint16_t pb = pattern_table(v);
    int row = y >> 3, py = y & 7, half = py >> 2;
    int bitmap = mode_m3(v);
    uint16_t pmask = bitmap ? pattern_mask(v) : 0xFF;
    uint16_t third = bitmap ? (uint16_t)((y >> 6) << 8) : 0;

    for (int col = 0; col < 32; ++col) {
        uint16_t chr = (uint16_t)(v->vram[(nb + row * 32 + col) & 0x3FFF] + third);
        uint8_t colors =
            v->vram[(pb + (chr & pmask) * 8 + (row & 3) * 2 + half) & 0x3FFF];
        uint8_t left  = resolve(v, colors >> 4);
        uint8_t right = resolve(v, colors & 0x0F);
        for (int px = 0; px < 4; ++px) out[col * 8 + px] = left;
        for (int px = 4; px < 8; ++px) out[col * 8 + px] = right;
    }
}

// M1+M2: no VRAM access, 40 columns of 4 pixels foreground, 2 background.
static void render_illegal_line(const tms9918_t *v, uint8_t *out) {
    uint8_t fg = main_fg(v), bg = main_bg(v);
    for (int col = 0; col < 40; ++col)
        for (int px = 0; px < 6; ++px)
            out[8 + col * 6 + px] = px < 4 ? fg : bg;
}

// ---------------------------------------------------------------------
// Sprity na jednom řádku — evaluace, koincidence, kreslení.
// Render sprite pixels in priority order, one scanline at a time.
// ---------------------------------------------------------------------
static void render_sprites_line(tms9918_t *v, int scanline, uint8_t *out) {
    const vdp_sprite_t *visible[4];
    int visible_count = 0;

    // evaluace ve vzestupném pořadí SAT
    for (uint8_t i = 0; i < v->sprite_count; ++i) {
        const vdp_sprite_t *s = &v->sprites[i];
        if (scanline < s->y || scanline >= s->y + s->displayed_size)
            continue;

        if (visible_count == 4) {
            // pátý sprite: latch do statusu, dokud jej software nepřečte.
            // The number goes first, then the event that makes it visible.
            if (!fifth_latched(v)) {
                v->status_number = s->index & 0x1F;
                v->fifth_count = (uint8_t)(v->fifth_count + 1);
            }
            break;
        }
        visible[visible_count++] = s;
    }

    // koincidence — jen dokud není bit 5 zalatchovaný
    if (!coll_latched(v) && visible_count >= 2) {
        uint8_t occupied[352];   // index = x + 32, rozsah -32..319
        memset(occupied, 0, sizeof occupied);
        for (int i = 0; i < visible_count; ++i) {
            if (sprite_row_collision(v, visible[i], scanline, occupied)) {
                v->coll_count = (uint8_t)(v->coll_count + 1);
                break;
            }
        }
    }

    // kreslení od zadu — nižší SAT index vyhrává
    for (int i = visible_count - 1; i >= 0; --i) {
        if (visible[i]->color == 0) continue;
        draw_sprite_row(v, visible[i], scanline, out);
    }
}

// ---------------------------------------------------------------------
// Veřejné řádkové API
// ---------------------------------------------------------------------
void vdp_render_line(tms9918_t *v, int y, uint8_t *out) {
    uint8_t bg = main_bg(v);
    memset(out, bg, VDP_WIDTH);        // framebuffer.fill(PALETTE[bg])

    if ((v->regs[1] & 0x40) == 0) return;   // display blank

    vdp_mode_t m = vdp_mode(v);
    switch (m) {
        case VDP_MODE_GRAPHICS_II:        render_graphics2_line(v, y, out); break;
        case VDP_MODE_MULTICOLOR:
        case VDP_MODE_MULTICOLOR_BITMAP:  render_multicolor_line(v, y, out); break;
        case VDP_MODE_TEXT:
        case VDP_MODE_TEXT_BITMAP:        render_text_line(v, y, out); break;
        case VDP_MODE_ILLEGAL:            render_illegal_line(v, out); break;
        default:                          render_graphics1_line(v, y, out); break;
    }

    if (mode_has_sprites(m)) render_sprites_line(v, y, out);
}

void vdp_end_frame(tms9918_t *v) {
    // bity 0-4 = poslední zpracovaný sprite; jen když 5S (bit 6) není
    // nastaven a jen pokud sprity vůbec běžely (display on, ne TEXT)
    if ((v->regs[1] & 0x40) == 0) return;
    if (!mode_has_sprites(vdp_mode(v))) return;
    if (!fifth_latched(v))
        v->status_number = v->last_sprite_processed & 0x1F;
}

void vdp_render_screen_line_rgb222(tms9918_t *v, int screen_y,
                                   uint8_t *out320) {
    uint8_t border = vdp_palette_rgb222[main_bg(v)];

    if (screen_y < VDP_BORDER_Y || screen_y >= VDP_BORDER_Y + VDP_HEIGHT) {
        memset(out320, border, VDP_SCREEN_W);
        return;
    }

    uint8_t idx[VDP_WIDTH];
    vdp_render_line(v, screen_y - VDP_BORDER_Y, idx);

    memset(out320, border, VDP_BORDER_X);
    for (int x = 0; x < VDP_WIDTH; ++x)
        out320[VDP_BORDER_X + x] = vdp_palette_rgb222[idx[x]];
    memset(out320 + VDP_BORDER_X + VDP_WIDTH, border, VDP_BORDER_X);
}
