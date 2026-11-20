#include "fb_draw.h"
#include <string.h>

// Standardní 5x7 font, ASCII 32..127, sloupce po 7 bitech.
static const uint8_t font5x7[96][5] = {
{0,0,0,0,0},{0,0,95,0,0},{0,7,0,7,0},{20,127,20,127,20},{36,42,127,42,18},{35,19,8,100,98},{54,73,85,34,80},{0,5,3,0,0},{0,28,34,65,0},{0,65,34,28,0},{20,8,62,8,20},{8,8,62,8,8},{0,80,48,0,0},{8,8,8,8,8},{0,96,96,0,0},{32,16,8,4,2},
{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},{0,54,54,0,0},{0,86,54,0,0},{8,20,34,65,0},{20,20,20,20,20},{0,65,34,20,8},{2,1,81,9,6},
{50,73,121,65,62},{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67},{0,127,65,65,0},{2,4,8,16,32},{0,65,65,127,0},{4,2,1,2,4},{64,64,64,64,64},{0,1,2,4,0},
{32,84,84,84,120},{127,72,68,68,56},{56,68,68,68,32},{56,68,68,72,127},{56,84,84,84,24},{8,126,9,1,2},{12,82,82,82,62},{127,8,4,4,120},{0,68,125,64,0},{32,64,68,61,0},{127,16,40,68,0},{0,65,127,64,0},{124,4,24,4,120},{124,8,4,4,120},{56,68,68,68,56},{124,20,20,20,8},
{8,20,20,24,124},{124,8,4,4,8},{72,84,84,84,32},{4,63,68,64,32},{60,64,64,32,124},{28,32,64,32,28},{60,64,48,64,60},{68,40,16,40,68},{12,80,80,80,60},{68,100,84,76,68},{0,8,54,65,0},{0,0,127,0,0},{0,65,54,8,0},{2,1,2,4,2},{127,127,127,127,127}
};

static uint8_t (*FB)[VGA_FB_W];

typedef enum {
    FB_ACCENT_NONE = 0,
    FB_ACCENT_ACUTE,
    FB_ACCENT_CARON,
    FB_ACCENT_RING
} fb_accent_t;

static uint32_t fb_next_codepoint(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;

    if (c < 0x80 || c == 0) {
        *s = (const char *)p;
        return c;
    }
    if ((c & 0xE0) == 0xC0 &&
        p[0] && (p[0] & 0xC0) == 0x80) {
        c = ((c & 0x1Fu) << 6) | (p[0] & 0x3Fu);
        *s = (const char *)(p + 1);
        return c;
    }
    if ((c & 0xF0) == 0xE0 &&
        p[0] && p[1] &&
        (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) {
        c = ((c & 0x0Fu) << 12) |
            ((p[0] & 0x3Fu) << 6) |
            (p[1] & 0x3Fu);
        *s = (const char *)(p + 2);
        return c;
    }

    if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2] &&
        (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        c = ((c & 7u) << 18) | ((p[0] & 0x3Fu) << 12) |
            ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
        *s = (const char *)(p + 3);
        return c;
    }
    *s = (const char *)p;
    return '?';
}

static char fb_base_char(uint32_t c, fb_accent_t *accent) {
    *accent = FB_ACCENT_NONE;
    switch (c) {
    case 0x00C1: *accent = FB_ACCENT_ACUTE; return 'A';
    case 0x00E1: *accent = FB_ACCENT_ACUTE; return 'a';
    case 0x010C: *accent = FB_ACCENT_CARON; return 'C';
    case 0x010D: *accent = FB_ACCENT_CARON; return 'c';
    case 0x010E: *accent = FB_ACCENT_CARON; return 'D';
    case 0x010F: *accent = FB_ACCENT_CARON; return 'd';
    case 0x00C9: *accent = FB_ACCENT_ACUTE; return 'E';
    case 0x00E9: *accent = FB_ACCENT_ACUTE; return 'e';
    case 0x011A: *accent = FB_ACCENT_CARON; return 'E';
    case 0x011B: *accent = FB_ACCENT_CARON; return 'e';
    case 0x00CD: *accent = FB_ACCENT_ACUTE; return 'I';
    case 0x00ED: *accent = FB_ACCENT_ACUTE; return 'i';
    case 0x0147: *accent = FB_ACCENT_CARON; return 'N';
    case 0x0148: *accent = FB_ACCENT_CARON; return 'n';
    case 0x00D3: *accent = FB_ACCENT_ACUTE; return 'O';
    case 0x00F3: *accent = FB_ACCENT_ACUTE; return 'o';
    case 0x0158: *accent = FB_ACCENT_CARON; return 'R';
    case 0x0159: *accent = FB_ACCENT_CARON; return 'r';
    case 0x0160: *accent = FB_ACCENT_CARON; return 'S';
    case 0x0161: *accent = FB_ACCENT_CARON; return 's';
    case 0x0164: *accent = FB_ACCENT_CARON; return 'T';
    case 0x0165: *accent = FB_ACCENT_CARON; return 't';
    case 0x00DA: *accent = FB_ACCENT_ACUTE; return 'U';
    case 0x00FA: *accent = FB_ACCENT_ACUTE; return 'u';
    case 0x016E: *accent = FB_ACCENT_RING; return 'U';
    case 0x016F: *accent = FB_ACCENT_RING; return 'u';
    case 0x00DD: *accent = FB_ACCENT_ACUTE; return 'Y';
    case 0x00FD: *accent = FB_ACCENT_ACUTE; return 'y';
    case 0x017D: *accent = FB_ACCENT_CARON; return 'Z';
    case 0x017E: *accent = FB_ACCENT_CARON; return 'z';
    default:
        return c < 128 ? (char)c : '?';
    }
}

static uint8_t fb_accent_row(fb_accent_t accent, int row) {
    switch (accent) {
    case FB_ACCENT_ACUTE:
        return row == -2 ? 8 : row == -1 ? 4 : 0;
    case FB_ACCENT_CARON:
        return row == -2 ? 10 : row == -1 ? 4 : 0;
    case FB_ACCENT_RING:
        return row == -2 || row == 0 ? 4 : row == -1 ? 10 : 0;
    case FB_ACCENT_NONE:
    default:
        return 0;
    }
}

static void fb_draw_accent(int x, int y, fb_accent_t accent, uint8_t fg,
                           int scale) {
    for (int row = -2; row <= 0; ++row) {
        uint8_t bits = fb_accent_row(accent, row);
        for (int col = 0; col < 5; ++col)
            if (bits & (1u << col))
                fb_fill_rect(x + col * scale, y + row * scale, scale, scale, fg);
    }
}

void fb_draw_begin(void) { FB = vga_framebuffer(); }

void fb_fill_rect(int x, int y, int w, int h, uint8_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > VGA_FB_W) w = VGA_FB_W - x;
    if (y + h > VGA_FB_H) h = VGA_FB_H - y;
    if (w <= 0 || h <= 0) return;
    for (int r = 0; r < h; ++r)
        memset(&FB[y + r][x], col, (size_t)w);
}

void fb_draw_char(int x, int y, char ch, uint8_t fg, uint8_t bg,
                  int scale, int with_bg) {
    unsigned c = (unsigned char)ch;
    if (c < 32 || c > 127) c = '?';
    const uint8_t *g = font5x7[c - 32];
    for (int gx = 0; gx < 5; ++gx) {
        for (int gy = 0; gy < 7; ++gy) {
            int on = (g[gx] >> gy) & 1u;
            if (!on && !with_bg) continue;
            uint8_t col = on ? fg : bg;
            fb_fill_rect(x + gx * scale, y + gy * scale, scale, scale, col);
        }
    }
}

void fb_draw_text(int x, int y, const char *s, uint8_t fg, uint8_t bg,
                  int scale, int with_bg) {
    while (*s) {
        fb_accent_t accent;
        char ch = fb_base_char(fb_next_codepoint(&s), &accent);
        fb_draw_char(x, y, ch, fg, bg, scale, with_bg);
        fb_draw_accent(x, y, accent, fg, scale);
        x += 6 * scale;
    }
}

int fb_text_width(const char *s, int scale) {
    int chars = 0;
    while (*s) {
        fb_next_codepoint(&s);
        ++chars;
    }
    return chars * 6 * scale;
}

void fb_text_scanline(const char *text, int row, uint8_t *pixels, unsigned width,
                      uint8_t fg, uint8_t bg) {
    memset(pixels, bg, width);
    unsigned x = 0;
    while (*text && x < width) {
        fb_accent_t accent;
        unsigned ch = (unsigned char)fb_base_char(fb_next_codepoint(&text), &accent);
        if (ch < 32 || ch > 127) ch = '?';
        uint8_t accents = fb_accent_row(accent, row);
        for (unsigned col = 0; col < 5 && x + col < width; ++col) {
            int lit = row >= 0 && row < 7 && ((font5x7[ch - 32][col] >> row) & 1u);
            if (lit || (accents & (1u << col))) pixels[x + col] = fg;
        }
        x += 6;
    }
}

void fb_text_ellipsize(char *dst, size_t size, const char *text, unsigned max_chars) {
    if (!size) return;
    dst[0] = 0;
    if (!text || !max_chars) return;
    unsigned count = (unsigned)fb_text_width(text, 1) / 6;
    if (count <= max_chars && strlen(text) < size) {
        memcpy(dst, text, strlen(text) + 1);
        return;
    }
    unsigned dots = max_chars < 3 ? max_chars : 3;
    if (dots >= size) dots = (unsigned)(size - 1);
    unsigned keep = max_chars - dots;
    size_t used = 0;
    for (unsigned i = 0; i < keep; ++i) {
        const char *begin = text;
        fb_next_codepoint(&text);
        size_t bytes = (size_t)(text - begin);
        if (bytes + dots + 1 > size - used) break;
        memcpy(dst + used, begin, bytes);
        used += bytes;
    }
    while (dots-- && used + 1 < size) dst[used++] = '.';
    dst[used] = 0;
}
