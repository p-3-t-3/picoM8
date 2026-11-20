// Obraz Ondry: 320×255 černobíle, VRAM D800–FFFF, prokládané adresování.
//
// capture() copies VRAM and display state on the emulation core.
// render() expands the snapshot into framebuffer pixels on the render core.
#include "ondra.h"

#include "vga_color.h"

#include <string.h>

static uint8_t monitor_color_index = ONDRA_MONITOR_WHITE;

static const uint8_t monitor_colors[ONDRA_MONITOR_COUNT] = {
    VGA_RGB4(3, 3, 3),   // white
    VGA_RGB4(0, 3, 0),   // green
    VGA_RGB4(3, 2, 0),   // amber
};

static const char *const monitor_color_names[ONDRA_MONITOR_COUNT] = {
    "bílý",
    "zelený",
    "jantarový",
};

static void ondra_capture(void *dst) {
    ondra_video_snapshot_t *snap = (ondra_video_snapshot_t *)dst;
    memcpy(snap->vram, ondra_ram() + ONDRA_VRAM_START, ONDRA_VRAM_SIZE);
    snap->rows = ondra_video_rows();
    snap->enabled = (uint8_t)ondra_video_enabled();
}

static void ondra_render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    const ondra_video_snapshot_t *snap = (const ondra_video_snapshot_t *)snapshot;
    uint8_t scratch[ONDRA_FB_W];

    unsigned rows = snap->rows;
    if (rows > ONDRA_FB_H) rows = ONDRA_FB_H;

    if (!snap->enabled || rows == 0) {
        for (unsigned y = 0; y < ONDRA_FB_H; ++y) {
            uint8_t *dst = fb + (size_t)y * pitch;
            uint8_t *row = video_row_begin(y, dst, scratch);
            memset(row, 0, ONDRA_FB_W);
            video_row_end(y, dst, row, ONDRA_FB_W);
        }
        return;
    }

    uint8_t fg = monitor_colors[monitor_color_index];
    for (unsigned dst_y = 0; dst_y < rows; ++dst_y) {
        unsigned y = rows - dst_y;
        uint8_t low = (uint8_t)((y >> 1) | ((y & 1u) << 7));
        uint8_t *live = fb + (size_t)dst_y * pitch;
        uint8_t *row = video_row_begin(dst_y, live, scratch);
        uint8_t *dst = row;

        for (unsigned col = 0; col < ONDRA_VIDEO_COLS; ++col) {
            // Sloupec 0 leží na FF00 a s každým dalším se adresa snižuje
            // o 0x100; low bajt je prokládaný podle řádku.
            uint16_t addr = (uint16_t)((0xFF00u - (col << 8)) | low);
            uint8_t bits = snap->vram[addr - ONDRA_VRAM_START];
            for (int bit = 7; bit >= 0; --bit)
                *dst++ = (bits & (1u << bit)) ? fg : 0x00;
        }
        video_row_end(dst_y, live, row, ONDRA_FB_W);
    }

    for (unsigned y = rows; y < ONDRA_FB_H; ++y) {
        uint8_t *dst = fb + (size_t)y * pitch;
        uint8_t *row = video_row_begin(y, dst, scratch);
        memset(row, 0, ONDRA_FB_W);
        video_row_end(y, dst, row, ONDRA_FB_W);
    }
}

const video_source_t ondra_video_source = {
    .name = "Ondra 320x255 mono",
    .width = ONDRA_FB_W,
    .height = ONDRA_FB_H,
    .snapshot_size = sizeof(ondra_video_snapshot_t),
    .capture = ondra_capture,
    .render = ondra_render,
};

int ondra_monitor_color_get(void) {
    return monitor_color_index;
}

void ondra_monitor_color_set(int index) {
    if (index >= 0 && index < ONDRA_MONITOR_COUNT)
        monitor_color_index = (uint8_t)index;
}

const char *ondra_monitor_color_name(int index) {
    if (index < 0 || index >= ONDRA_MONITOR_COUNT)
        index = ONDRA_MONITOR_WHITE;
    return monitor_color_names[index];
}
