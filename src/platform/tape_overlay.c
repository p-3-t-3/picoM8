#include "tape_overlay.h"
#include "fb_draw.h"
#include <stdio.h>
#include <string.h>

enum { MARGIN = 4, PADDING = 2, ICON_W = 17, ICON_H = 9, GAP = 4, HEIGHT = 13 };

static char label[192];
static unsigned overlay_x, overlay_width, text_width;
static const machine_iface_t *last_machine;
static uint32_t last_name_hash, finished_at;
static int last_percent = -1, finished;

static int icon_pixel(int x, int y) {
    if (!x || x == ICON_W - 1 || !y || y == ICON_H - 1) return 1;
    for (int center = 5; center <= 11; center += 6) {
        int dx = x - center;
        if ((y == 2 || y == 6) && dx >= -1 && dx <= 1) return 1;
        if (y >= 3 && y <= 5 && (dx == -2 || dx == 2)) return 1;
    }
    return 0;
}

static void compose_row(unsigned y, uint8_t *row, unsigned width) {
    if (overlay_x + overlay_width > width) return;
    row += overlay_x;
    y -= MARGIN;
    const uint8_t fg = VGA_RGB4(3, 3, 3), bg = VGA_RGB4(0, 0, 0);
    memset(row, bg, overlay_width);
    fb_text_scanline(label, (int)y - 3, row + PADDING + ICON_W + GAP,
                      text_width, fg, bg);
    if (y >= PADDING && y < PADDING + ICON_H)
        for (int ix = 0; ix < ICON_W; ++ix)
            if (icon_pixel(ix, (int)y - PADDING)) row[PADDING + ix] = fg;
}

void tape_overlay_prepare(const machine_iface_t *machine, uint32_t now_ms) {
    machine_tape_status_t status = {0};
    if (!machine || !machine->tape_status || !machine->tape_status(&status) ||
        !status.name || !status.name[0]) {
        last_machine = NULL;
        last_percent = -1;
        finished = 0;
        video_set_row_overlay(0, 0, NULL);
        return;
    }

    int percent = status.percent < 0 ? 0 : status.percent > 100 ? 100 : status.percent;
    uint32_t name_hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)status.name; *p; ++p)
        name_hash = (name_hash ^ *p) * 16777619u;
    int changed = machine != last_machine || name_hash != last_name_hash;
    if (changed || percent < 100) finished = 0;
    if (percent == 100 && !finished) {
        finished = 1;
        finished_at = now_ms;
    }
    if (finished && (uint32_t)(now_ms - finished_at) >= 2000u) {
        video_set_row_overlay(0, 0, NULL);
        return;
    }
    video_set_row_overlay(MARGIN, HEIGHT, compose_row);
    if (!changed && percent == last_percent) return;
    last_machine = machine;
    last_name_hash = name_hash;
    last_percent = percent;

    char suffix[9];
    snprintf(suffix, sizeof suffix, ": %d%%", percent);
    unsigned max_chars = (VGA_FB_W - 2 * MARGIN - 2 * PADDING - ICON_W - GAP) / 6;
    fb_text_ellipsize(label, sizeof label - sizeof suffix, status.name,
                      max_chars - (unsigned)strlen(suffix));
    strcat(label, suffix);
    text_width = (unsigned)fb_text_width(label, 1);
    overlay_width = 2 * PADDING + ICON_W + GAP + text_width;
    overlay_x = VGA_FB_W - MARGIN - overlay_width;
}
