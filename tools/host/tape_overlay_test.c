#include "../../src/platform/tape_overlay.h"
#include "../../src/platform/fb_draw.h"
#include "../../src/machines/ondra/ondra.h"
#include "../../src/machines/pmd85/pmd85.h"
#include "../../src/machines/sapi1/sapi1.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t framebuffer[VGA_FB_H][VGA_FB_W];
static uint8_t reference[VGA_FB_H][VGA_FB_W];
static int mounted, percent;
static const char *name;
static unsigned queries;
static uint32_t now_ms;
static uint8_t screen_color = VGA_RGB4(0, 0, 1);
static sapi1_state_t sapi1_state;
sapi1_state_t *sapi1 = &sapi1_state;
static uint8_t ondra_rows = 255;
static int ondra_enabled = 1;

uint8_t *ondra_ram(void) { return machine_ram; }
uint8_t ondra_video_rows(void) { return ondra_rows; }
int ondra_video_enabled(void) { return ondra_enabled; }
uint8_t *pmd85_ram(void) { return machine_ram; }

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return framebuffer; }

static int status(machine_tape_status_t *out) {
    ++queries;
    if (!mounted) return 0;
    out->name = name; out->percent = percent;
    return 1;
}

static const machine_iface_t machine = {.name = "Cassette test", .tape_status = status};

static void capture(void *dst) { *(uint8_t *)dst = 0; }

static void render(const void *snapshot, uint8_t *fb, unsigned pitch) {
    (void)snapshot;
    uint8_t scratch[VGA_FB_W], before[VGA_FB_W];
    for (unsigned y = 0; y < VGA_FB_H; ++y) {
        uint8_t *live = fb + y * pitch;
        uint8_t *row = video_row_begin(y, live, scratch);
        memcpy(before, live, sizeof before);
        memset(row, screen_color, VGA_FB_W);
        // Drawing the machine must leave the displayed overlay untouched until
        // the completed screen + overlay row is ready to commit.
        if (row != live) assert(!memcmp(before, live, sizeof before));
        video_row_end(y, live, row, VGA_FB_W);
    }
}

static void draw(const machine_iface_t *m) {
    tape_overlay_prepare(m, now_ms);
    video_publish();
    assert(video_consume(&framebuffer[0][0], VGA_FB_W));
}

static const video_source_t source = {
    .name = "Overlay composition test", .width = VGA_FB_W, .height = VGA_FB_H,
    .snapshot_size = 1, .capture = capture, .render = render
};

static void base(void) { memset(framebuffer, VGA_RGB4(0, 0, 1), sizeof framebuffer); }

static int left_edge(void) {
    uint8_t original = VGA_RGB4(0, 0, 1);
    for (unsigned x = 0; x < VGA_FB_W; ++x)
        if (framebuffer[4][x] != original) return (int)x;
    return -1;
}

static void geometry(void) {
    int left = left_edge();
    assert(left >= 4 && left < VGA_FB_W - 4);
    uint8_t original = VGA_RGB4(0, 0, 1), white = VGA_RGB4(3, 3, 3);
    for (int y = 0; y < VGA_FB_H; ++y) for (int x = 0; x < VGA_FB_W; ++x) {
        uint8_t v = framebuffer[y][x];
        if (y < 4 || y >= 17 || x < left || x >= VGA_FB_W - 4) assert(v == original);
        else assert(!v || v == white);
    }
    /* Rectangle and two hollow reels. */
    assert(framebuffer[6][left + 2] == white);
    assert(framebuffer[14][left + 18] == white);
    assert(!framebuffer[10][left + 7] && !framebuffer[10][left + 13]);
    assert(framebuffer[8][left + 7] == white && framebuffer[8][left + 13] == white);
}

static void font_rows(void) {
    const char *text = "A čá Ůň 🎵";
    base(); fb_draw_begin();
    fb_draw_text(20, 12, text, VGA_RGB4(3, 3, 3), VGA_RGB4(0, 0, 1), 1, 0);
    unsigned width = (unsigned)fb_text_width(text, 1);
    uint8_t row[VGA_FB_W];
    for (int y = -2; y < 7; ++y) {
        fb_text_scanline(text, y, row, width, VGA_RGB4(3, 3, 3), VGA_RGB4(0, 0, 1));
        assert(!memcmp(row, &framebuffer[12 + y][20], width));
    }
    char shortened[32];
    fb_text_ellipsize(shortened, sizeof shortened, "česká-páska.tap", 8);
    assert(!strcmp(shortened, "česká..."));
    fb_text_ellipsize(shortened, sizeof shortened, "🎵🎵🎵🎵🎵", 4);
    assert(!strcmp(shortened, "🎵..."));
    fb_text_ellipsize(shortened, 5, "čččč", 20);
    assert(!strcmp(shortened, "..."));
    fb_text_ellipsize(shortened, sizeof shortened, "abc", 2); assert(!strcmp(shortened, ".."));
    fb_text_ellipsize(shortened, 1, "abc", 8); assert(!shortened[0]);
}

static void machine_renderers(void) {
    const video_source_t *sources[] = {
        &ondra_video_source, &ondra_video_source, &ondra_video_source,
        &pmd85_video_source, &sapi1_video_source, &sapi1_video_source
    };
    static uint8_t expected[VGA_FB_H][VGA_FB_W];
    memset(machine_ram, 0x55, MACHINE_RAM_SIZE);
    for (unsigned i = 0; i < sizeof sources / sizeof sources[0]; ++i) {
        const video_source_t *s = sources[i];
        ondra_rows = i == 1 ? 8 : 255;
        ondra_enabled = i != 2;
        sapi1->installed[SAPI1_AND] = i != 5;
        void *snapshot = malloc(s->snapshot_size); assert(snapshot);
        s->capture(snapshot);
        tape_overlay_prepare(NULL, now_ms);
        base(); s->render(snapshot, &framebuffer[0][0], VGA_FB_W);
        memcpy(reference, framebuffer, sizeof reference);
        memcpy(expected, framebuffer, sizeof expected);
        name = "example.tap"; mounted = 1; percent = 42;
        draw(&machine);
        int left = left_edge(); assert(left >= 4);
        for (unsigned y = 4; y < 17; ++y)
            memcpy(&expected[y][left], &framebuffer[y][left], VGA_FB_W - 4 - left);
        // Real renderers must preserve the composed overlay on every redraw,
        // including Ondra's disabled screen and partially blanked display.
        for (unsigned frame = 0; frame < 3; ++frame) {
            s->render(snapshot, &framebuffer[0][0], VGA_FB_W);
            assert(!memcmp(expected, framebuffer, sizeof expected));
        }
        percent = 100; tape_overlay_prepare(&machine, now_ms);
        s->render(snapshot, &framebuffer[0][0], VGA_FB_W);
        now_ms += 2000; tape_overlay_prepare(&machine, now_ms);
        s->render(snapshot, &framebuffer[0][0], VGA_FB_W);
        assert(!memcmp(reference, framebuffer, sizeof reference));
        percent = 42; tape_overlay_prepare(&machine, now_ms);
        s->render(snapshot, &framebuffer[0][0], VGA_FB_W);
        assert(!memcmp(expected, framebuffer, sizeof expected));
        free(snapshot);
    }
}

int main(void) {
    assert(video_init(&source));
    font_rows(); base();
    memcpy(reference, framebuffer, sizeof reference);
    draw(NULL);
    machine_iface_t cartridge = {.name = "Cartridge only"};
    draw(&cartridge); assert(!queries);
    draw(&machine); assert(queries == 1);
    assert(!memcmp(framebuffer, reference, sizeof reference));
    mounted = 1; name = "example.tap"; percent = 42;
    draw(&machine); geometry();
    int left = left_edge();
    fb_draw_begin();
    for (int y = 0; y < 9; ++y) for (int x = 0; x < 6 * 16; ++x) framebuffer[30 + y][x] = 0;
    fb_draw_text(0, 32, "example.tap: 42%", VGA_RGB4(3, 3, 3), 0, 1, 0);
    for (int y = 0; y < 9; ++y)
        assert(!memcmp(&framebuffer[5 + y][left + 23], &framebuffer[30 + y][0], 6 * 16));

    name = "A very long cassette filename čřšťůabcdefghijklmnopqrstuvwxyz0123456789.tap";
    base(); draw(&machine); geometry();
    char label[192];
    unsigned max_chars = (VGA_FB_W - 8 - 4 - 17 - 4) / 6;
    fb_text_ellipsize(label, sizeof label, name, max_chars - 5);
    assert(strstr(label, "...") && (unsigned)fb_text_width(label, 1) / 6 == max_chars - 5);

    name = "example.tap"; percent = -20; base(); draw(&machine);
    memcpy(reference, framebuffer, sizeof reference);
    percent = 0; base(); draw(&machine); assert(!memcmp(reference, framebuffer, sizeof reference));
    percent = 200; base(); draw(&machine); memcpy(reference, framebuffer, sizeof reference);
    percent = 100; base(); draw(&machine); assert(!memcmp(reference, framebuffer, sizeof reference));
    // Repeated frame updates cannot restart the completion timer.
    now_ms = 1999; draw(&machine); geometry();
    now_ms = 2000; draw(&machine); assert(left_edge() == -1);
    now_ms = 5000; draw(&machine); assert(left_edge() == -1);
    percent = 0; draw(&machine); geometry();
    percent = 100; draw(&machine); geometry();
    now_ms = 7000; draw(&machine); assert(left_edge() == -1);
    name = "another.tap"; draw(&machine); geometry();
    now_ms = 8999; draw(&machine); geometry();
    now_ms = 9000; draw(&machine); assert(left_edge() == -1);
    mounted = 0; draw(&machine); assert(left_edge() == -1);
    mounted = 1; now_ms = UINT32_MAX - 999u; draw(&machine); geometry();
    now_ms = 999; draw(&machine); geometry();
    now_ms = 1000; draw(&machine); assert(left_edge() == -1);
    // Eject restores the underlying screen without an explicit framebuffer clear.
    percent = 42; draw(&machine); geometry();
    mounted = 0; draw(&machine); assert(left_edge() == -1);
    mounted = 1; name = ""; draw(&machine); assert(left_edge() == -1);
    name = NULL; draw(&machine); assert(left_edge() == -1);

    machine_renderers();

    name = "Galaxie.tap"; percent = 42;
    /* A native framebuffer preview of the same renderer used by both platforms. */
    screen_color = 0; draw(&machine); fb_draw_begin();
    fb_draw_text(12, 38, "picoM8 cassette overlay", VGA_RGB4(0, 3, 0), 0, 1, 0);
    FILE *f = fopen("tape_overlay.ppm", "wb"); assert(f);
    fprintf(f, "P6\n320 256\n255\n");
    for (unsigned y = 0; y < VGA_FB_H; ++y) for (unsigned x = 0; x < VGA_FB_W; ++x) {
        unsigned v = framebuffer[y][x];
        fputc(((v >> VGA_R_SHIFT) & VGA_CHAN_MAX(VGA_R_BITS)) * 255 / VGA_CHAN_MAX(VGA_R_BITS), f);
        fputc(((v >> VGA_G_SHIFT) & VGA_CHAN_MAX(VGA_G_BITS)) * 255 / VGA_CHAN_MAX(VGA_G_BITS), f);
        fputc(((v >> VGA_B_SHIFT) & VGA_CHAN_MAX(VGA_B_BITS)) * 255 / VGA_CHAN_MAX(VGA_B_BITS), f);
    }
    fclose(f);
    puts("Tape overlay: layout, UTF-8, Ondra/PMD/SAPI screen composition, completion timeout, rewind, media change, timer wrap and eject passed");
    return 0;
}
