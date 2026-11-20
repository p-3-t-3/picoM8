#include "../../src/machines/sapi1/sapi1.h"
#include "../../src/platform/vga_color.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t machine_ram[MACHINE_RAM_SIZE];
static sapi1_state_t state;
sapi1_state_t *sapi1 = &state;

int main(void) {
    static const uint8_t expected[] = {VGA_RGB4(3, 3, 3), VGA_RGB4(0, 3, 0), VGA_RGB4(3, 2, 0)};
    static const char *const names[] = {"bílý", "zelený", "jantarový"};
    assert(sapi1_monitor_color_get() == SAPI1_MONITOR_GREEN);
    sapi1_monitor_color_set(-1); sapi1_monitor_color_set(SAPI1_MONITOR_COUNT);
    assert(sapi1_monitor_color_get() == SAPI1_MONITOR_GREEN);
    sapi1->installed[SAPI1_AND] = 1;
    memset(machine_ram + 0x3800, 0x20, 2048);
    machine_ram[0x3800] = 1; /* AND-1 A glyph. */
    void *snapshot = malloc(sapi1_video_source.snapshot_size);
    enum { PITCH = 328 };
    uint8_t *frame = malloc(PITCH * 256), *mask = calloc(320 * 256, 1);
    assert(snapshot && frame && mask);
    sapi1_video_source.capture(snapshot);
    for (unsigned color = 0; color < SAPI1_MONITOR_COUNT; ++color) {
        sapi1_monitor_color_set((int)color);
        assert(!strcmp(sapi1_monitor_color_name((int)color), names[color]));
        assert(sapi1_monitor_color_value() == expected[color]);
        memset(frame, 0xcc, PITCH * 256);
        /* Re-render the same captured frame: colour changes do not need CPU changes. */
        sapi1_video_source.render(snapshot, frame, PITCH);
        unsigned lit = 0;
        for (unsigned y = 0; y < 256; ++y) for (unsigned x = 0; x < PITCH; ++x) {
            uint8_t pixel = frame[y * PITCH + x];
            if (x >= 320) { assert(pixel == 0xcc); continue; }
            assert(pixel == 0 || pixel == expected[color]);
            if (x < 40 || x >= 280 || y < 8 || y >= 248) assert(!pixel);
            if (!color) mask[y * 320 + x] = pixel != 0;
            else assert(mask[y * 320 + x] == (pixel != 0));
            lit += pixel != 0;
        }
        assert(lit > 0 && frame[8 * PITCH + 41] == expected[color]);
        assert(!sapi1->cycles && machine_ram[0x3800] == 1);
    }
    free(snapshot); free(frame); free(mask);
    printf("SAPI-1 RGB%d: White/Green/Amber colours, glyphs and black margins passed\n", PICOM8_VGA_RGB_BITS);
    return 0;
}
