#include "vga_line_map.h"
#include "vga_timing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { OUTPUT_HEIGHT = VGA_V_ACTIVE, SOURCE_ROWS = 256 };

static void check_view(unsigned source_y, unsigned height, unsigned scale) {
    struct {
        uint16_t before;
        uint16_t rows[OUTPUT_HEIGHT];
        uint16_t after;
    } guarded = { .before = 0x1234, .after = 0x5678 };
    uint16_t original[OUTPUT_HEIGHT];
    unsigned top = (OUTPUT_HEIGHT - height * scale) / 2;

    vga_build_line_map(original, OUTPUT_HEIGHT, source_y, height, scale, 0);
    for (unsigned enabled = 0; enabled < 2; ++enabled) {
        unsigned copies[SOURCE_ROWS] = {0};
        vga_build_line_map(guarded.rows, OUTPUT_HEIGHT, source_y, height,
                           scale, enabled);
        for (unsigned y = 0; y < OUTPUT_HEIGHT; ++y) {
            unsigned row = guarded.rows[y];
            if (y < top || y >= top + height * scale) {
                assert(row == VGA_LINE_BLACK && original[y] == VGA_LINE_BLACK);
                continue;
            }
            if (row == VGA_LINE_BLACK) {
                assert(enabled && (y - top + 1) % scale == 0);
            } else {
                assert(row < SOURCE_ROWS && row == original[y]);
                ++copies[row];
            }
        }
        for (unsigned row = 0; row < SOURCE_ROWS; ++row)
            assert(copies[row] == (row >= source_y && row < source_y + height
                   ? scale - enabled : 0));
        assert(guarded.before == 0x1234 && guarded.after == 0x5678);
    }

    // Disabling restores every repeated line, including the last source row.
    vga_build_line_map(guarded.rows, OUTPUT_HEIGHT, source_y, height, scale, 0);
    assert(!memcmp(guarded.rows, original, sizeof original));
}

int main(void) {
    uint16_t rows[OUTPUT_HEIGHT];
    check_view(0, 256, 3);   // Ondra / PMD and full-frame TMS9918 view.
    check_view(32, 192, 3);  // Cropped TMS9918 at 3x, with borders.
    check_view(32, 192, 4);  // SORD M5 / MSX1 4x view fills XGA.
    check_view(0, 192, 4);   // Maximum 768-line image, no vertical borders.
    check_view(255, 1, 3);
    check_view(255, 1, 4);
    vga_build_line_map(rows, OUTPUT_HEIGHT, 0, 256, 3, 1);
    assert(rows[0] == 0 && rows[1] == 0 && rows[2] == VGA_LINE_BLACK);
    assert(rows[3] == 1 && rows[765] == 255 && rows[766] == 255);
    assert(rows[767] == VGA_LINE_BLACK);
    vga_build_line_map(rows, OUTPUT_HEIGHT, 32, 192, 4, 1);
    assert(rows[0] == 32 && rows[1] == 32 && rows[2] == 32);
    assert(rows[3] == VGA_LINE_BLACK && rows[4] == 33);
    assert(rows[764] == 223 && rows[766] == 223 && rows[767] == VGA_LINE_BLACK);
    puts("PASS: XGA scanlines preserve all source rows, crops, borders and 3x/4x scaling; Off restores the original map");
}
