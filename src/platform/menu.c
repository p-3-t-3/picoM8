// Sdílené menu picoM8: úvodní animace, výběr stroje, seznamy, zprávy
// a runtime menu. Stroje sem dodávají jen data (viz menu.h), takže tu
// není žádný kód pro konkrétní stroj.
#include "menu.h"
#include "fb_draw.h"
#include "machine_images.h"
#include "hid_keys.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
#include "vga.h"
#include "emulation_profile.h"
#include "tape_overlay.h"

#include "pico/stdlib.h"
#include <stdio.h>
#include <string.h>

#define MENU_AUTOBOOT_FRAMES  600u      // 10 s při 60 Hz
#define MENU_REPEAT_FRAMES    8

typedef struct {
    uint16_t x;
    uint8_t y;
    uint8_t w;
    uint8_t color;
} boot_logo_run_t;

#include "boot_logo_data.inc"

static char menu_subtitle[40] = "picoM8";

// ---------------------------------------------------------------------
// Klávesnice
// ---------------------------------------------------------------------
static void wait_frame_pump(void) {
    uint32_t frame = vga_frame_count();
    while (vga_frame_count() == frame) {
        usb_keyboard_host_task();
        tight_loop_contents();
    }
}

static int confirm_held(void) {
    return usb_keyboard_input_usage_held(HID_ENTER) ||
           usb_keyboard_input_usage_held(HID_KP_ENTER) ||
           usb_keyboard_input_usage_held(HID_RIGHT);
}

static int close_held(void) {
    return usb_keyboard_input_usage_held(HID_ESC);
}

static int menu_control_held(void) {
    return usb_keyboard_input_usage_held(HID_UP) ||
           usb_keyboard_input_usage_held(HID_DOWN) ||
           confirm_held() ||
           close_held();
}

static void wait_controls_released(void) {
    while (menu_control_held())
        wait_frame_pump();
}

// ---------------------------------------------------------------------
// Úvodní animace
// ---------------------------------------------------------------------
#define BOOT_BLACK VGA_RGB4(0, 0, 0)
#define BOOT_GREEN VGA_RGB4(0, 2, 1)     // #00AA55
#define BOOT_AMBER VGA_RGB4(3, 2, 0)
#define BOOT_WHITE VGA_RGB4(3, 3, 3)
#define BOOT_Y_OFFSET 7
#define BOOT_PROMPT_Y (158 + BOOT_Y_OFFSET)
#define BOOT_SLOGAN_Y (173 + BOOT_Y_OFFSET)
#define BOOT_VGA_FPS 60
#define BOOT_TEXT_STEP_FRAMES 4
#define BOOT_FINAL_HOLD_FRAMES (2 * BOOT_VGA_FPS)
#define BOOT_STRIPE_Y 143           // řádky loga od této výšky = proužek
#define BOOT_DOT_COUNT 3

static const uint8_t boot_dot_x[BOOT_DOT_COUNT] = { 146, 157, 168 };
static const uint8_t boot_dot_rows[5] = {
    0x0Eu, 0x1Fu, 0x1Fu, 0x1Fu, 0x0Eu
};

static uint8_t boot_logo_color(uint8_t color) {
    switch (color) {
    case 1: return BOOT_GREEN;
    case 3: return BOOT_WHITE;
    default: return BOOT_BLACK;
    }
}

static int boot_skip_held(void) {
    return usb_keyboard_input_usage_held(0x25) ||   // 8
           usb_keyboard_input_usage_held(0x60);     // keypad 8
}

static int wait_boot_frames(int frames) {
    for (int i = 0; i < frames; ++i) {
        wait_frame_pump();
        // if (menu_control_held() || boot_skip_held())
        if (boot_skip_held())
            return 1;
    }
    return 0;
}

static size_t utf8_visible_bytes(const char *s, size_t visible_chars) {
    const unsigned char *p = (const unsigned char *)s;
    while (*p && visible_chars) {
        if (*p < 0x80) {
            ++p;
        } else if ((*p & 0xE0) == 0xC0 &&
                   p[1] && (p[1] & 0xC0) == 0x80) {
            p += 2;
        } else if ((*p & 0xF0) == 0xE0 &&
                   p[1] && p[2] &&
                   (p[1] & 0xC0) == 0x80 &&
                   (p[2] & 0xC0) == 0x80) {
            p += 3;
        } else {
            ++p;
        }
        --visible_chars;
    }
    return (size_t)((const char *)p - s);
}

static size_t utf8_len(const char *s) {
    size_t count = 0;
    while (*s) {
        size_t bytes = utf8_visible_bytes(s, 1);
        s += bytes ? bytes : 1;
        ++count;
    }
    return count;
}

static void draw_boot_dot(int x, int y, uint8_t color) {
    fb_fill_rect(x, y, 5, 5, BOOT_BLACK);
    for (int row = 0; row < 5; ++row) {
        uint8_t bits = boot_dot_rows[row];
        for (int col = 0; col < 5; ++col) {
            if (bits & (1u << (4 - col)))
                fb_fill_rect(x + col, y + row, 1, 1, color);
        }
    }
}

static void draw_boot_dots(int value) {
    for (int i = 0; i < BOOT_DOT_COUNT; ++i) {
        int bit = (value >> (BOOT_DOT_COUNT - 1 - i)) & 1;
        draw_boot_dot(boot_dot_x[i], 141 + BOOT_Y_OFFSET,
                      bit ? BOOT_AMBER : BOOT_GREEN);
    }
}

// stripe = 1: jen zelený proužek pod logem, stripe = 0: jen nápis picoM8.
static void draw_boot_logo_part(int stripe) {
    for (unsigned i = 0;
         i < sizeof boot_logo_runs / sizeof boot_logo_runs[0]; ++i) {
        const boot_logo_run_t *run = &boot_logo_runs[i];
        if ((run->y >= BOOT_STRIPE_Y) != stripe)
            continue;
        fb_fill_rect(run->x, run->y + BOOT_Y_OFFSET, run->w, 1,
                     boot_logo_color(run->color));
    }
}

static void draw_boot_centered_text(const char *text, int y, uint8_t fg,
                                    size_t visible_chars) {
    char line[48];
    size_t bytes = utf8_visible_bytes(text, visible_chars);
    if (bytes >= sizeof line) bytes = sizeof line - 1;
    memcpy(line, text, bytes);
    line[bytes] = '\0';

    fb_fill_rect(0, y - 3, VGA_FB_W, 14, BOOT_BLACK);
    int x = (VGA_FB_W - fb_text_width(text, 1)) / 2;
    fb_draw_text(x, y, line, fg, BOOT_BLACK, 1, 0);
}

static void draw_boot_prompt(const char *text, size_t visible_chars) {
    char line[48];
    size_t bytes = utf8_visible_bytes(text, visible_chars);
    if (bytes >= sizeof line) bytes = sizeof line - 1;
    memcpy(line, text, bytes);
    line[bytes] = '\0';

    const int marker_w = fb_text_width("> ", 1);
    int x = (VGA_FB_W - marker_w - fb_text_width(text, 1)) / 2;
    fb_fill_rect(0, BOOT_PROMPT_Y - 3, VGA_FB_W, 14, BOOT_BLACK);
    fb_draw_text(x, BOOT_PROMPT_Y, ">", BOOT_AMBER, BOOT_BLACK, 1, 0);
    fb_draw_text(x + marker_w, BOOT_PROMPT_Y, line, BOOT_WHITE,
                 BOOT_BLACK, 1, 0);
}

void menu_boot_logo(void) {
    const char *prompt = "Meet your new mate";

    // 1) prázdná obrazovka jen s proužkem, tečky počítají binárně
    fb_draw_begin();
    fb_fill_rect(0, 0, VGA_FB_W, VGA_FB_H, BOOT_BLACK);
    draw_boot_logo_part(1);
    draw_boot_dots(0);
    if (wait_boot_frames(24)) return;

    for (int value = 0; value < (1 << BOOT_DOT_COUNT); ++value) {
        draw_boot_dots(value);
        if (wait_boot_frames(BOOT_VGA_FPS)) return;
    }

    // 2) výzva
    size_t prompt_chars = utf8_len(prompt);
    for (size_t n = 0; n <= prompt_chars; ++n) {
        draw_boot_prompt(prompt, n);
        if (wait_boot_frames(BOOT_TEXT_STEP_FRAMES)) return;
    }
    if (wait_boot_frames(30)) return;

    // 3) velké logo
    draw_boot_logo_part(0);
    if (wait_boot_frames(BOOT_VGA_FPS)) return;

    // 4) slogan

    const char *slogan = "Protože jeden osmibit nestačí.";
    size_t slogan_chars = utf8_len(slogan);
    for (size_t n = 0; n <= slogan_chars; ++n) {
        draw_boot_centered_text(slogan, BOOT_SLOGAN_Y, BOOT_AMBER, n);
        if (wait_boot_frames(BOOT_TEXT_STEP_FRAMES)) return;
    }
    wait_boot_frames(BOOT_FINAL_HOLD_FRAMES);
}

// ---------------------------------------------------------------------
// Kreslení
// ---------------------------------------------------------------------
#define MENU_ROW_X      26
#define MENU_DETAIL_X   128

void menu_set_subtitle(const char *text) {
    snprintf(menu_subtitle, sizeof menu_subtitle, "%s",
             (text && *text) ? text : "picoM8");
}

static void draw_menu_header_ex(const char *title, int show_subtitle) {
    fb_draw_begin();
    fb_fill_rect(0, 0, VGA_FB_W, VGA_FB_H, C_BG);
    fb_draw_text(10, 6, "pico", BOOT_WHITE, C_BG, 2, 0);
    fb_draw_text(58, 6, "M8", BOOT_GREEN, C_BG, 2, 0);
    // A single-line title sits on the logo's bottom edge. Two-line headers
    // keep the title higher to leave room for the subtitle.
    fb_draw_text(98, show_subtitle ? 7 : 13, title,
                 BOOT_AMBER, C_BG, 1, 0);
    if (show_subtitle)
        fb_draw_text(98, 20, menu_subtitle, C_DIM, C_BG, 1, 0);
    fb_fill_rect(10, 32, 72, 1, C_ACCENT);
    fb_fill_rect(98, 32, VGA_FB_W - 108, 1, C_ACCENT);
}

static void draw_menu_header(const char *title) {
    draw_menu_header_ex(title, 1);
}

static void draw_menu_footer(const char *text) {
    fb_fill_rect(0, VGA_FB_H - 20, VGA_FB_W, 20, C_BG);
    fb_fill_rect(8, VGA_FB_H - 20, VGA_FB_W - 16, 1, C_ACCENT);
    fb_draw_text(8, VGA_FB_H - 14, text, C_DIM, C_BG, 1, 0);
}

// h je nejvyšší výška rámečku. Písmo má 7 px (y..y+6) a okraj nad ním
// i pod ním musí být stejný, proto se sudá výška zkrátí o 1 px.
// `w` is the row box width from x = 8 (the machine list uses the left half).
static uint8_t draw_menu_row_w(int y, int h, int selected, const char *text, int w) {
    enum { GLYPH_H = 7 };
    uint8_t bg = selected ? C_SEL : C_BG;
    int pad = (h - GLYPH_H) / 2;
    int top = y - pad;
    h = GLYPH_H + 2 * pad;
    fb_fill_rect(8, top, w, h, bg);
    if (selected)
        fb_fill_rect(8, top, 2, h, BOOT_AMBER);
    fb_draw_text(14, y, selected ? ">" : " ",
                 selected ? BOOT_AMBER : C_DIM, bg, 1, 1);
    fb_draw_text(MENU_ROW_X, y, text, C_TEXT, bg, 1, 1);
    return bg;
}

static uint8_t draw_menu_row(int y, int h, int selected, const char *text) {
    return draw_menu_row_w(y, h, selected, text, VGA_FB_W - 16);
}

static int visible_first_for_selection(int selected, int count,
                                       int visible_rows) {
    if (visible_rows <= 0 || count <= visible_rows) return 0;
    if (selected < 0) selected = 0;
    if (selected >= count) selected = count - 1;

    int first = selected - visible_rows / 2;
    if (first < 0) first = 0;
    if (first > count - visible_rows) first = count - visible_rows;
    return first;
}

// ---------------------------------------------------------------------
// Společná smyčka výběru: šipky, Enter, Esc, autorepeat a autoboot.
// ---------------------------------------------------------------------
typedef void (*menu_draw_fn)(int selected, void *ctx);

static int navigate(int count, int selected, menu_draw_fn draw, void *ctx,
                    unsigned flags) {
    if (count <= 0) return MENU_NONE;
    if (selected < 0 || selected >= count) selected = 0;
    draw(selected, ctx);

    int prev_up = 0, prev_down = 0;
    int prev_confirm = confirm_held();
    int prev_close = close_held();
    int repeat = 0;
    int saw_key = 0;
    uint32_t start = vga_frame_count();

    for (;;) {
        wait_frame_pump();
        int up = usb_keyboard_input_usage_held(HID_UP);
        int down = usb_keyboard_input_usage_held(HID_DOWN);
        int confirm = confirm_held();
        int close = close_held();
        if (up || down || confirm || close) saw_key = 1;

        if ((flags & MENU_FLAG_AUTOBOOT) && !saw_key &&
            vga_frame_count() - start > MENU_AUTOBOOT_FRAMES)
            return selected;
        if ((flags & MENU_FLAG_CANCEL) && close && !prev_close) {
            wait_controls_released();
            return MENU_NONE;
        }
        if (confirm && !prev_confirm) {
            wait_controls_released();
            return selected;
        }

        int step = 0;
        if (up && !prev_up) { step = -1; repeat = 0; }
        else if (down && !prev_down) { step = 1; repeat = 0; }
        else if (up || down) {
            if (++repeat >= MENU_REPEAT_FRAMES) {
                repeat = 0;
                step = up ? -1 : 1;
            }
        }
        if (step) {
            selected = (selected + count + step) % count;
            draw(selected, ctx);
        }

        prev_up = up;
        prev_down = down;
        prev_confirm = confirm;
        prev_close = close;
    }
}

// ---------------------------------------------------------------------
// Shared viewport for runtime menus, file lists and selection dialogs.
// Only row contents and footer text differ; layout and scrolling do not.
// ---------------------------------------------------------------------
enum {
    MENU_Y0 = 54,
    MENU_ROW_H = 16,
    MENU_ROW_BOX_H = 13,
    MENU_CONTENT_Y = MENU_Y0 - 7,
    MENU_FOOTER_Y = VGA_FB_H - 20,
    MENU_VISIBLE_ROWS = (MENU_FOOTER_Y - MENU_Y0) / MENU_ROW_H
};

typedef void (*menu_render_row_fn)(int index, int y, int selected, void *ctx);
typedef void (*menu_footer_fn)(char *text, size_t size, int first, int last,
                               int count, void *ctx);

typedef struct {
    const char *title;
    int count;
    int show_subtitle;
    menu_render_row_fn row;
    menu_footer_fn footer;
    void *ctx;
    // Optional right-hand pane for the selected item (machine picture).
    void (*aside)(int selected, void *ctx);
    int drawn;
    int first;
    int selected;
} menu_view_t;

static void draw_view_row(const menu_view_t *view, int index, int first,
                           int selected) {
    view->row(index, MENU_Y0 + (index - first) * MENU_ROW_H,
              index == selected, view->ctx);
}

static void draw_view(int selected, void *ctx) {
    menu_view_t *view = (menu_view_t *)ctx;
    int first = visible_first_for_selection(selected, view->count,
                                             MENU_VISIBLE_ROWS);
    int last = first + MENU_VISIBLE_ROWS;
    if (last > view->count) last = view->count;

    if (!view->drawn) {
        draw_menu_header_ex(view->title, view->show_subtitle);
    } else if (first == view->first) {
        // A stationary viewport only needs the old and new selection rows.
        if (view->selected >= first && view->selected < last)
            draw_view_row(view, view->selected, first, selected);
        if (selected != view->selected) {
            draw_view_row(view, selected, first, selected);
            if (view->aside) view->aside(selected, view->ctx);
        }
        view->selected = selected;
        return;
    } else {
        // Leave the header alone when scrolling; clear stale content rows.
        fb_fill_rect(0, MENU_CONTENT_Y, VGA_FB_W,
                     MENU_FOOTER_Y - MENU_CONTENT_Y, C_BG);
    }

    for (int i = first; i < last; ++i)
        draw_view_row(view, i, first, selected);
    if (view->aside) view->aside(selected, view->ctx);

    char footer[64];
    view->footer(footer, sizeof footer, first, last, view->count, view->ctx);
    draw_menu_footer(footer);
    view->drawn = 1;
    view->first = first;
    view->selected = selected;
}

// Text lists are an adapter over the same viewport as runtime menus.
typedef struct {
    const char *unit;
    menu_row_fn row;
    void *ctx;
    unsigned flags;
} list_view_t;

static void draw_list_row(int index, int y, int selected, void *ctx) {
    const list_view_t *list = (const list_view_t *)ctx;
    char line[48];
    line[0] = '\0';
    list->row(index, line, sizeof line, list->ctx);
    draw_menu_row(y, MENU_ROW_BOX_H, selected, line);
}

static void list_footer(char *text, size_t size, int first, int last,
                         int count, void *ctx) {
    const list_view_t *list = (const list_view_t *)ctx;
    snprintf(text, size, "%s %d-%d z %d | %s",
             list->unit, count ? first + 1 : 0, last, count,
             (list->flags & MENU_FLAG_CANCEL) ? "Enter=OK | Esc=zpět"
                                              : "Šipky+Enter");
}

int menu_select_list(const char *title, const char *unit, int count,
                     int selected, menu_row_fn row, void *ctx,
                     unsigned flags) {
    list_view_t list = { unit, row, ctx, flags };
    menu_view_t view = {
        .title = title, .count = count, .show_subtitle = 1,
        .row = draw_list_row, .footer = list_footer, .ctx = &list
    };
    return navigate(count, selected, draw_view, &view, flags);
}

// ---------------------------------------------------------------------
// Výběr stroje
// ---------------------------------------------------------------------
// Left half: the machine list; right half: its picture, name and CPU.
enum {
    MACHINE_ROW_W = 148,                        // row boxes x = 8..155
    MACHINE_PANE_X = 164,
    MACHINE_PANE_W = VGA_FB_W - 8 - MACHINE_PANE_X,
    MACHINE_IMAGE_Y = MENU_Y0 - 4,
    MACHINE_IMAGE_H = 102,                      // tallest picture
};

static void machine_list_row(int index, int y, int selected, void *ctx) {
    (void)ctx;
    char name[24];
    fb_text_ellipsize(name, sizeof name, machine_list[index]->name, 20);
    draw_menu_row_w(y, MENU_ROW_BOX_H, selected, name, MACHINE_ROW_W);
}

// Board colours by palette index (bits 0-6, 0 = background); bit 7 set:
// the next byte holds the run length - 2.
static void draw_machine_image(const machine_image_t *image, int x0, int y0) {
    uint8_t (*fb)[VGA_FB_W] = vga_framebuffer();
    int x = 0, y = 0;
    for (uint32_t i = 0; i < image->run_count && y < image->height; ++i) {
        uint8_t b = image->runs[i];
        int n = 1;
        if ((b & 0x80u) && i + 1 < image->run_count) n = image->runs[++i] + 2;
        uint8_t index = b & 0x7fu;
        while (n--) {
            if (index) fb[y0 + y][x0 + x] = image->palette[index];
            if (++x == image->width) {
                x = 0;
                if (++y == image->height) break;
            }
        }
    }
}

static void machine_aside(int selected, void *ctx) {
    (void)ctx;
    const machine_iface_t *m = machine_list[selected];
    fb_fill_rect(MACHINE_PANE_X, MENU_CONTENT_Y, MACHINE_PANE_W,
                 MENU_FOOTER_Y - MENU_CONTENT_Y - 2, C_BG);
    const machine_image_t *image = m->image;
    if (image && image->width <= MACHINE_PANE_W && image->height <= MACHINE_IMAGE_H)
        draw_machine_image(image, MACHINE_PANE_X + (MACHINE_PANE_W - image->width) / 2,
                           MACHINE_IMAGE_Y + (MACHINE_IMAGE_H - image->height) / 2);
    char text[32];
    int y = MACHINE_IMAGE_Y + MACHINE_IMAGE_H + 10;
    fb_text_ellipsize(text, sizeof text, m->name, MACHINE_PANE_W / 6);
    fb_draw_text(MACHINE_PANE_X + (MACHINE_PANE_W - fb_text_width(text, 1)) / 2, y,
                 text, C_TEXT, C_BG, 1, 1);
    unsigned khz = (unsigned)((m->cpu_hz + 500u) / 1000u);
    snprintf(text, sizeof text, "%s %u.%03u MHz", m->cpu_name, khz / 1000u, khz % 1000u);
    fb_draw_text(MACHINE_PANE_X + (MACHINE_PANE_W - fb_text_width(text, 1)) / 2, y + 14,
                 text, C_DIM, C_BG, 1, 1);
}

int menu_select_machine(int default_index) {
    menu_set_subtitle("Scroll Lock = menu během emulace");
    list_view_t list = { "Počítač", NULL, NULL, 0 };
    menu_view_t view = {
        .title = "Výběr počítače", .count = machine_count, .show_subtitle = 1,
        .row = machine_list_row, .footer = list_footer, .ctx = &list,
        .aside = machine_aside,
    };
    int index = navigate(machine_count, default_index, draw_view, &view, 0);
    return index >= 0 ? index : 0;
}

// ---------------------------------------------------------------------
// Zpráva
// ---------------------------------------------------------------------
void menu_notice(const char *headline, const char *detail) {
    draw_menu_header("Zpráva");
    fb_draw_text(10, 56, headline ? headline : "Zpráva", C_TEXT, C_BG, 1, 1);
    fb_draw_text(10, 76, detail ? detail : "", C_ACCENT, C_BG, 1, 1);
    draw_menu_footer("Pracuji...");
}

void menu_message(const char *headline, const char *detail) {
    draw_menu_header("Zpráva");
    fb_draw_text(10, 56, headline ? headline : "Zpráva", C_TEXT, C_BG, 1, 1);
    fb_draw_text(10, 76, detail ? detail : "", C_ACCENT, C_BG, 1, 1);
    draw_menu_footer("Enter");

    wait_controls_released();
    while (!confirm_held() && !close_held()) wait_frame_pump();
    wait_controls_released();
}

// ---------------------------------------------------------------------
// Runtime menu
// ---------------------------------------------------------------------
static const char *detail_reset(void) { return "reset stroje"; }
static const char *detail_restart(void) { return "výběr počítače"; }

static int led_mode = LED_STRIP_AUTO;
int menu_led_mode(void) { return led_mode; }
static const char *detail_leds(void) {
    static const char *const names[LED_STRIP_MODES] = {
        "při změně", "vždy", "vypnuto"
    };
    return names[led_mode];
}
#if PICOM8_ENABLE_SCANLINES
static const char *detail_scanlines(void) {
    return vga_get_scanlines() ? "On" : "Off";
}
#endif

static void confirm_reset_row(int index, char *line, size_t line_size,
                              void *ctx) {
    static const char *const rows[] = {
        "Ne, zpět do menu",
        "Ano, resetovat",
    };
    (void)ctx;
    snprintf(line, line_size, "%s", rows[index]);
}

// Výchozí je „Ne“, stejně jako u restartu.
static menu_exit_t confirm_reset(void) {
    menu_set_subtitle("Rozběhnutý program se zastaví");
    return menu_select_list("Resetovat stroj?", "Volba", 2, 0,
                             confirm_reset_row, NULL, MENU_FLAG_CANCEL) == 1
        ? MENU_EXIT_RESET : MENU_EXIT_RESUME;
}

static void confirm_restart_row(int index, char *line, size_t line_size,
                                void *ctx) {
    (void)ctx;
    snprintf(line, line_size, "%s",
             index ? "Ano, restartovat" : "Ne, zpět do menu");
}

// Restart zahodí rozběhnutý program, proto se potvrzuje. Výchozí je „Ne“,
// takže ani dvojí Enter restart nespustí.
static int confirm_restart(void) {
    menu_set_subtitle("Rozběhnutý program se ztratí");
    return menu_select_list("Restartovat picoM8?", "Volba", 2, 0,
                            confirm_restart_row, NULL,
                            MENU_FLAG_CANCEL) == 1;
}

// Shared controls can be placed between machine-specific groups.
enum {
#if PICOM8_ENABLE_SCANLINES
    COMMON_SCANLINES,
#endif
    COMMON_LEDS,
    COMMON_RESET,
#if PICOM8_PROFILE_8080
    COMMON_PROFILE,
#endif
    COMMON_RESTART
};

static const machine_menu_item_t common_items[] = {
#if PICOM8_ENABLE_SCANLINES
    [COMMON_SCANLINES] = { "Scanlines", detail_scanlines, NULL },
#endif
    [COMMON_LEDS]    = { "LED", detail_leds, NULL },
    [COMMON_RESET]   = { "Reset", detail_reset, NULL },
#if PICOM8_PROFILE_8080
    [COMMON_PROFILE] = { "8080 cost profile", NULL, NULL },
#endif
    [COMMON_RESTART] = { "Restart picoM8", detail_restart, NULL },
};

#define COMMON_ITEM_COUNT \
    ((int)(sizeof common_items / sizeof common_items[0]))
#define MAIN_MACHINE_ITEMS_MAX 48

// Nonnegative IDs are original machine indices, negative IDs shared actions.
// Drawing and activation use this same list after inserting the controls.
typedef struct {
    const machine_menu_t *menu;
    int count;
    int8_t ids[MAIN_MACHINE_ITEMS_MAX + COMMON_ITEM_COUNT];
} main_view_t;

static int insertion_index(int requested, int count) {
    return requested > 0 && requested <= count ? requested : count;
}

// Scanlines (and LED right after it) go before the machine item
// scanlines_before, Reset before reset_before; on the same index the
// display controls come first. Profile and Restart close the list.
static void main_build_rows(main_view_t *main, const machine_iface_t *machine) {
    const machine_menu_t *menu = main->menu;
    int machine_count = menu && menu->count > 0 ? menu->count : 0;
    if (machine_count > MAIN_MACHINE_ITEMS_MAX) machine_count = MAIN_MACHINE_ITEMS_MAX;
    int display_before = insertion_index(menu ? menu->scanlines_before : 0, machine_count);
    int reset_before = insertion_index(menu ? menu->reset_before : 0, machine_count);
    int has_leds = machine->leds && machine->led_count && machine->led_state;
    int n = 0;
    for (int i = 0; i <= machine_count; ++i) {
        if (i == display_before) {
#if PICOM8_ENABLE_SCANLINES
            main->ids[n++] = (int8_t)(-1 - COMMON_SCANLINES);
#endif
            if (has_leds) main->ids[n++] = (int8_t)(-1 - COMMON_LEDS);
        }
        if (i == reset_before) main->ids[n++] = (int8_t)(-1 - COMMON_RESET);
        if (i < machine_count) main->ids[n++] = (int8_t)i;
    }
#if PICOM8_PROFILE_8080
    main->ids[n++] = (int8_t)(-1 - COMMON_PROFILE);
#endif
    main->ids[n++] = (int8_t)(-1 - COMMON_RESTART);
    main->count = n;
}

static int main_row_id(const main_view_t *main, int index) {
    return main->ids[index];
}

static void draw_main_row(int index, int y, int selected, void *ctx) {
    const main_view_t *main = (const main_view_t *)ctx;
    // Refer to the original descriptors directly, without a copied/capped list.
    int id = main_row_id(main, index);
    const machine_menu_item_t *item = id >= 0
        ? &main->menu->items[id] : &common_items[-1 - id];
    uint8_t bg = draw_menu_row(y, MENU_ROW_BOX_H, selected, item->label);

    const char *detail = item->detail ? item->detail() : NULL;
    if (!detail || !*detail) return;

    char text[30];              // 29 znaků se vejde vedle popisku
    snprintf(text, sizeof text, "%s", detail);
    if (item->swatch) {
        uint8_t color = item->swatch();
        fb_fill_rect(MENU_DETAIL_X, y - 1, 8, 8, color);
        fb_draw_text(MENU_DETAIL_X + 14, y, text, color, bg, 1, 1);
    } else {
        fb_draw_text(MENU_DETAIL_X, y, text, C_DIM, bg, 1, 1);
    }
}

static void main_footer(char *text, size_t size, int first, int last,
                         int count, void *ctx) {
    (void)ctx;
    // Keep performance information and show the range when rows are hidden.
    char range[24] = "";
    if (count > MENU_VISIBLE_ROWS)
        snprintf(range, sizeof range, " | %d-%d/%d", first + 1, last, count);
    uint32_t fps_x10 = picom8_perf_fps_x10();
    snprintf(text, size, "%lu,%lu sn/s | zátěž %lu%%%s | Esc=zpět",
             (unsigned long)(fps_x10 / 10u), (unsigned long)(fps_x10 % 10u),
             (unsigned long)picom8_perf_load_percent(), range);
}

menu_exit_t menu_run_machine(const machine_iface_t *machine) {
    const machine_menu_t *menu = machine->menu;

    // Menu kreslí přes celý framebuffer; stroj může mít nastavený zvětšený
    // výřez (SORD M5), ve kterém by se menu ořízlo.
    vga_menu_view(1);
    main_view_t main = { .menu = menu };
    main_build_rows(&main, machine);
    menu_view_t view = {
        .title = machine->name, .count = main.count,
        .row = draw_main_row, .footer = main_footer, .ctx = &main
    };

    if (menu && menu->open) menu->open();

    int selected = 0;
    for (;;) {
        // Podmenu stroje si podnadpis mohou přepsat, proto se nastaví
        // při každém návratu do hlavního menu.
        view.drawn = 0;       // podmenu mohlo přepsat celý framebuffer
        int choice = navigate(view.count, selected, draw_view, &view,
                              MENU_FLAG_CANCEL);
        if (choice == MENU_NONE) {
            if (menu && menu->cancel) menu->cancel();
            vga_menu_view(0);
            return MENU_EXIT_RESUME;
        }

        selected = choice;
        int id = main_row_id(&main, choice);
        if (id < 0) {
            int common = -1 - id;
#if PICOM8_PROFILE_8080
            if (common == COMMON_PROFILE) {
                emuprof_show_menu();
                continue;
            }
#endif
#if PICOM8_ENABLE_SCANLINES
            if (common == COMMON_SCANLINES) {
                vga_set_scanlines(!vga_get_scanlines());
                continue;
            }
#endif
            if (common == COMMON_LEDS) {
                led_mode = (led_mode + 1) % LED_STRIP_MODES;
                continue;
            }
            if (common == COMMON_RESET) {
                menu_exit_t reset = confirm_reset();
                if (reset != MENU_EXIT_RESUME) {
                    vga_menu_view(0);
                    return reset;
                }
            } else if (common == COMMON_RESTART && confirm_restart()) {
                return MENU_EXIT_RESTART;
            }
            continue;
        }

        machine_menu_result_t action = menu->select(id);
        if (action == MACHINE_MENU_RESET) {
            vga_menu_view(0);
            return MENU_EXIT_RESET;
        }
        if (action == MACHINE_MENU_NMI && machine->nmi) {
            vga_menu_view(0);
            return MENU_EXIT_NMI;
        }
        if (action == MACHINE_MENU_RESUME) {
            vga_menu_view(0);
            return MENU_EXIT_RESUME;
        }
    }
}
