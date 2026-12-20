#include "tape_overlay.h"
#include "fb_draw.h"
#include <stdio.h>
#include <string.h>

enum { MARGIN = 4, PADDING = 2, ICON_W = 17, ICON_H = 9, GAP = 4, HEIGHT = 13 };
// LED: 7x7 dot level with the text, its label after LED_TEXT_GAP pixels.
enum { LED_D = 7, LED_TOP = 3, LED_TEXT_GAP = 3, LED_ITEM_GAP = 6,
       LED_HOLD_MS = 2000 };

static char label[192];
static unsigned overlay_x, overlay_width, text_width;
static const machine_iface_t *last_machine;
static uint32_t last_name_hash, finished_at;
static int last_percent = -1, finished, tape_visible;

static const machine_iface_t *led_machine;
static uint8_t led_bits, led_recent, led_count;
static uint32_t led_changed_at;
static unsigned led_width, led_label_width[MACHINE_LED_MAX];
static int leds_visible;
static unsigned led_top;            // first row of the LED band (bottom right)

static const uint8_t led_dot[LED_D]  = { 0x1C, 0x3E, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C };
static const uint8_t led_ring[LED_D] = { 0x1C, 0x22, 0x41, 0x41, 0x41, 0x22, 0x1C };

static int icon_pixel(int x, int y) {
    if (!x || x == ICON_W - 1 || !y || y == ICON_H - 1) return 1;
    for (int center = 5; center <= 11; center += 6) {
        int dx = x - center;
        if ((y == 2 || y == 6) && dx >= -1 && dx <= 1) return 1;
        if (y >= 3 && y <= 5 && (dx == -2 || dx == 2)) return 1;
    }
    return 0;
}

static void compose_leds(unsigned y, uint8_t *row) {
    const uint8_t bg = VGA_RGB4(0, 0, 0), text = VGA_RGB4(2, 2, 2),
                  unlit = VGA_RGB4(1, 1, 1);
    const machine_led_t *leds = led_machine->leds;
    memset(row, bg, led_width);
    unsigned x = PADDING;
    for (unsigned i = 0; i < led_count; ++i) {
        unsigned dy = y - LED_TOP;
        if (y >= LED_TOP && dy < LED_D) {
            int lit = (led_bits >> i) & 1u;
            uint8_t mask = lit ? led_dot[dy] : led_ring[dy];
            uint8_t color = lit ? leds[i].color : unlit;
            for (unsigned dx = 0; dx < LED_D; ++dx)
                if (mask & (0x40u >> dx)) row[x + dx] = color;
        }
        x += LED_D + LED_TEXT_GAP;
        fb_text_scanline(leds[i].label, (int)y - 3, row + x,
                         led_label_width[i], text, bg);
        x += led_label_width[i] + LED_ITEM_GAP;
    }
}

static void compose_row(unsigned y, uint8_t *row, unsigned width) {
    if (leds_visible && y >= led_top && y - led_top < HEIGHT &&
        MARGIN + led_width <= width) {
        compose_leds(y - led_top, row + width - MARGIN - led_width);
        return;
    }
    if (y < MARGIN || y - MARGIN >= HEIGHT) return;
    y -= MARGIN;
    if (!tape_visible || overlay_x + overlay_width > width) return;
    row += overlay_x;
    const uint8_t fg = VGA_RGB4(3, 3, 3), bg = VGA_RGB4(0, 0, 0);
    memset(row, bg, overlay_width);
    fb_text_scanline(label, (int)y - 3, row + PADDING + ICON_W + GAP,
                      text_width, fg, bg);
    if (y >= PADDING && y < PADDING + ICON_H)
        for (int ix = 0; ix < ICON_W; ++ix)
            if (icon_pixel(ix, (int)y - PADDING)) row[PADDING + ix] = fg;
}

// AUTO shows the strip for LED_HOLD_MS after any change, so a blink is seen
// but a steady LED (Ondra often keeps one lit) does not cover the picture.
static void prepare_leds(const machine_iface_t *machine, uint32_t now_ms,
                         int mode) {
    leds_visible = 0;
    if (!machine || !machine->leds || !machine->led_count ||
        !machine->led_state || mode == LED_STRIP_OFF) {
        led_machine = NULL;
        return;
    }
    unsigned count = machine->led_count < MACHINE_LED_MAX
                   ? machine->led_count : MACHINE_LED_MAX;
    uint8_t bits = (uint8_t)(machine->led_state() & ((1u << count) - 1u));
    if (machine != led_machine) {
        led_machine = machine;
        led_count = (uint8_t)count;
        led_width = 2 * PADDING - LED_ITEM_GAP;
        for (unsigned i = 0; i < count; ++i) {
            led_label_width[i] = (unsigned)fb_text_width(machine->leds[i].label, 1);
            led_width += LED_D + LED_TEXT_GAP + led_label_width[i] + LED_ITEM_GAP;
        }
        led_bits = bits;
        led_recent = 0;
    } else if (bits != led_bits) {
        led_bits = bits;
        led_recent = 1;
        led_changed_at = now_ms;
    }
    if (led_recent && (uint32_t)(now_ms - led_changed_at) >= LED_HOLD_MS)
        led_recent = 0;
    leds_visible = mode == LED_STRIP_ALWAYS || led_recent;
}

static void prepare_tape(const machine_iface_t *machine, uint32_t now_ms) {
    machine_tape_status_t status = {0};
    tape_visible = 0;
    if (!machine || !machine->tape_status || !machine->tape_status(&status) ||
        !status.name || !status.name[0]) {
        last_machine = NULL;
        last_percent = -1;
        finished = 0;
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
    if (finished && (uint32_t)(now_ms - finished_at) >= 2000u) return;
    tape_visible = 1;
    if (!changed && percent == last_percent) return;
    last_machine = machine;
    last_name_hash = name_hash;
    last_percent = percent;

    char suffix[9];
    snprintf(suffix, sizeof suffix, ": %d%%", percent);
    int max_chars = ((int)VGA_FB_W - 2 * MARGIN - 2 * PADDING - ICON_W - GAP) / 6 -
                    (int)strlen(suffix);
    if (max_chars < 0) max_chars = 0;
    fb_text_ellipsize(label, sizeof label - sizeof suffix, status.name,
                      (unsigned)max_chars);
    strcat(label, suffix);
    text_width = (unsigned)fb_text_width(label, 1);
    overlay_width = 2 * PADDING + ICON_W + GAP + text_width;
    overlay_x = VGA_FB_W - MARGIN - overlay_width;
}

void tape_overlay_prepare_leds(const machine_iface_t *machine, uint32_t now_ms,
                               int led_mode) {
    prepare_leds(machine, now_ms, led_mode);
    prepare_tape(machine, now_ms);
    // The cassette sits at the top right, the LEDs at the bottom right of the
    // machine's picture, where they cover the least of most screens.
    unsigned height = machine && machine->video && machine->video->height
                    ? machine->video->height : VGA_FB_H;
    if (height > VGA_FB_H) height = VGA_FB_H;
    led_top = height >= 2 * (MARGIN + HEIGHT) ? height - MARGIN - HEIGHT : MARGIN;
    if (leds_visible || tape_visible)
        video_set_row_overlays(tape_visible ? MARGIN : 0, tape_visible ? HEIGHT : 0,
                               leds_visible ? led_top : 0, leds_visible ? HEIGHT : 0,
                               compose_row);
    else
        video_set_row_overlay(0, 0, NULL);
}

void tape_overlay_prepare(const machine_iface_t *machine, uint32_t now_ms) {
    tape_overlay_prepare_leds(machine, now_ms, LED_STRIP_AUTO);
}
