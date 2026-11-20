#include "sapi1.h"
#include "../../platform/vga_color.h"
#include <string.h>

typedef struct { uint8_t cells[2048], blink, present; } sapi1_video_snapshot_t;

/* Display preference, changed and rendered on the menu/video core. */
static uint8_t monitor_color_index = SAPI1_MONITOR_GREEN;
static const uint8_t monitor_colors[SAPI1_MONITOR_COUNT] = {
    VGA_RGB4(3, 3, 3), VGA_RGB4(0, 3, 0), VGA_RGB4(3, 2, 0)
};
static const char *const monitor_color_names[SAPI1_MONITOR_COUNT] = {
    "bílý", "zelený", "jantarový"
};

int sapi1_monitor_color_get(void) { return monitor_color_index; }

void sapi1_monitor_color_set(int index) {
    if (index >= 0 && index < SAPI1_MONITOR_COUNT) monitor_color_index = (uint8_t)index;
}

const char *sapi1_monitor_color_name(int index) {
    return monitor_color_names[index >= 0 && index < SAPI1_MONITOR_COUNT ? index : SAPI1_MONITOR_WHITE];
}

uint8_t sapi1_monitor_color_value(void) { return monitor_colors[monitor_color_index]; }

static void capture(void *dst) {
    sapi1_video_snapshot_t *s = (sapi1_video_snapshot_t *)dst;
    memcpy(s->cells, machine_ram + 0x3800, sizeof s->cells);
    s->blink = (uint8_t)((sapi1->cycles / (SAPI1_CPU_HZ / 2)) & 1);
    s->present = sapi1->installed[SAPI1_AND];
}

static void render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    const sapi1_video_snapshot_t *s = (const sapi1_video_snapshot_t *)snapshot;
    const uint8_t fg = sapi1_monitor_color_value();
    uint8_t scratch[320];
    for (unsigned y = 0; y < 256; ++y) {
        uint8_t *live = fb + y * pitch;
        uint8_t *out = video_row_begin(y, live, scratch);
        unsigned row = (y - 8u) / 10u, gy = (y - 8u) % 10u;
        /* Margins and content are disjoint; each scanout pixel is written once. */
        memset(out, 0, 40);
        for (unsigned col = 0; col < 40;) {
            uint8_t cell = (s->present && row < 24) ? s->cells[row * 64 + col] : 0x20;
            unsigned attr = cell >> 6;
            unsigned width = attr == 3 && col < 39 ? 2 : 1;
            unsigned scale = attr == 3 ? 2 : 1;
            unsigned bits = gy < 7 ? sapi1_font[cell & 63][gy] : 0;
            if (attr == 1 && s->blink) bits = 0;
            if (attr == 2 && gy == 8 && !s->blink) bits = 31;
            if (row >= 24) bits = 0;
            for (unsigned x = 0; x < width * 6; ++x) {
                unsigned gx = x / scale;
                out[40 + col * 6 + x] = gx < 5 && (bits & (16u >> gx)) ? fg : 0;
            }
            col += width;
        }
        memset(out + 280, 0, 40);
        video_row_end(y, live, out, 320);
    }
}

const video_source_t sapi1_video_source = {
    .name = "SAPI-1 AND-1", .width = 320, .height = 256,
    .snapshot_size = sizeof(sapi1_video_snapshot_t),
    .capture = capture, .render = render
};
