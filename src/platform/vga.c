// =====================================================================
// vga.c — implementace SVGA scanline generátoru (viz vga.h)
// ---------------------------------------------------------------------
// Framebuffer drží nativních 320x256 pixelů strojů. PIO/DMA jej při
// scanoutu zvětší 3x do XGA 1024x768. TMS9918A může použít výřez 4x.
//
// sysclk nastavuje volající (main setup) PŘED vga_init().
// =====================================================================
#include "vga.h"
#include "vga_line_map.h"
#include "vga_timing.h"

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "vga.pio.h"
#include "vga_rgb_setup.h"

// --- zapojení desky (profil v platformio.ini, viz vga_color.h) -------
// RGB vždy začíná na GP0, sync je hned za posledním bitem barvy:
//   6bit RGB222: GP0..5 barva, GP6 sync, GP7 VSYNC (nebo PWM zvuk)
//   8bit RGB332: GP0..7 barva, GP8 CSYNC (VSYNC pin deska nemá)
#define PIN_RGB_BASE   0
#define PIN_RGB_COUNT  PICOM8_VGA_RGB_BITS
#define PIN_RGB_MASK   (((1u << PIN_RGB_COUNT) - 1u) << PIN_RGB_BASE)
#define PIN_HSYNC      (PIN_RGB_BASE + PIN_RGB_COUNT)
#if PICOM8_VGA_RGB_BITS == 6
#define PIN_VSYNC      (PIN_HSYNC + 1)
#endif

// Který RGB program se nahraje do PIO. Obě varianty mají shodné časování,
// 8bitová jen posílá celý bajt na piny místo 6 bitů a paddingu.
#if PICOM8_VGA_RGB_BITS == 8
#define RGB_PROGRAM      rgb8_program
#define RGB_CONFIG       rgb8_program_get_default_config
#else
#define RGB_PROGRAM      rgb_program
#define RGB_CONFIG       rgb_program_get_default_config
#endif

#define VGA_PIO        pio0
// Značka černého řádku v line_map. Řádky framebufferu jsou 0..255, proto
// line_map musí být širší než uint8_t.
#define SVGA_BLACK_ROW VGA_LINE_BLACK

#ifndef PICOM8_SYS_CLOCK_KHZ
#define PICOM8_SYS_CLOCK_KHZ (F_CPU / 1000u)
#endif

#ifndef PICOM8_VGA_SYNC_COMPOSITE
#define PICOM8_VGA_SYNC_COMPOSITE 0
#endif

// XGA uses negative sync. An optional board-level inversion is applied
// at the pin without changing the PIO programs.
#ifndef PICOM8_VGA_SYNC_INVERT
#define PICOM8_VGA_SYNC_INVERT 0
#endif

#if PICOM8_VGA_RGB_BITS == 8 && !PICOM8_VGA_SYNC_COMPOSITE
#error "8bitova RGB deska ma jen CSYNC: nastav PICOM8_VGA_SYNC_COMPOSITE=1"
#endif

#ifndef PICOM8_VGA_DMA_IRQ_PRIORITY
#define PICOM8_VGA_DMA_IRQ_PRIORITY 2
#endif

#if PICOM8_SYS_CLOCK_KHZ < VGA_PIXEL_CLOCK_KHZ
#error "XGA scanout requires PICOM8_SYS_CLOCK_KHZ >= 65000"
#endif

// Framebuffer. Řádek zarovnaný na 4 B kvůli 32bit DMA čtení.
static uint8_t fb[VGA_FB_H][VGA_FB_W] __attribute__((aligned(4)));
static uint8_t black_line[VGA_FB_W] __attribute__((aligned(4)));

static PIO  pio   = VGA_PIO;
static uint sm_hs = 0, sm_vs = 1, sm_rgb = 2;
static uint off_rgb;
static int  dma_ch = -1;            // framebuffer row
// Side margins in the machine's border colour. When the scaled window
// leaves room (3x: 320 -> 960 of 1024), every scanline is three chained
// transfers: left margin, framebuffer row, right margin. The PIO program
// stays unchanged and only clocks out a wider line; its 30 slots are full.
static int  dma_left = -1, dma_right = -1;
#define VGA_MARGIN_WORDS 2u         // 8 source pixels per side
static uint16_t margin_words;       // 0 or VGA_MARGIN_WORDS for this window
static volatile uint32_t border_word;   // four border pixels, read by DMA
static uint8_t  border_color;       // machine border, black during menus
static volatile uint32_t scanline;      // 0..767, řádek právě armovaný do DMA
static volatile uint32_t frame_count;
static volatile int suspended;
static vga_scale_t scale_mode = VGA_SCALE_FULL;
static uint16_t line_map[VGA_V_ACTIVE];

// Scanovaný výřez framebufferu; výchozí je celý framebuffer dvojnásobně.
static uint16_t win_x, win_y;
static uint16_t win_w = VGA_FB_W, win_h = VGA_FB_H;
static uint8_t  win_scale = VGA_DEFAULT_SCALE;
static uint16_t win_words = VGA_FB_W / 4;

// Menu potřebuje celý framebuffer; přání stroje se zatím jen zapamatuje.
static int menu_view;
static uint16_t saved_x, saved_y, saved_w = VGA_FB_W, saved_h = VGA_FB_H;
static uint8_t  saved_scale = VGA_DEFAULT_SCALE;
static int mapped_scanlines;
#if PICOM8_ENABLE_SCANLINES
static int scanlines_enabled;
#endif

static int scanlines_active(void) {
#if PICOM8_ENABLE_SCANLINES
    return scanlines_enabled && !menu_view;
#else
    return 0;
#endif
}

static inline const uint8_t *scanline_ptr(uint32_t y) {
    const uint16_t src_line = line_map[y];
    return (src_line == SVGA_BLACK_ROW) ? black_line : &fb[src_line][win_x];
}

// Pixels clocked out per line: the window plus the border margins.
static uint16_t scan_width(void) {
    return (uint16_t)(win_w + 8u * margin_words);
}

static int irq_channel(void) { return margin_words ? dma_right : dma_ch; }

static void update_margins(void) {
    margin_words = (uint32_t)(win_w + 8u * VGA_MARGIN_WORDS) * win_scale <= VGA_H_ACTIVE
        ? VGA_MARGIN_WORDS : 0u;
}

static void update_border_word(void) {
    uint8_t c = menu_view ? 0u : border_color;
    border_word = 0x01010101u * c;
}

// Který řádek framebufferu se objeví na kterém řádku SVGA.
static void build_line_map(void) {
    mapped_scanlines = scanlines_active();
    vga_build_line_map(line_map, VGA_V_ACTIVE, win_y, win_h, win_scale,
                       mapped_scanlines);
}

static void prime_rgb(void) {
    vga_prime_rgb_registers(pio, sm_rgb, off_rgb,
                            vga_rgb_delay_loops(scan_width(), win_scale),
                            scan_width());
}

// Load one line into the channels without starting them.
// Scanline gaps (black rows) keep black margins too.
static const uint32_t black_word = 0;

static inline void __not_in_flash_func(load_line)(uint32_t y) {
    const uint8_t *row = scanline_ptr(y);
    dma_channel_set_trans_count(dma_ch, win_words, false);
    dma_channel_set_read_addr(dma_ch, row, false);
    if (margin_words) {
        const volatile uint32_t *margin = row == black_line ? &black_word : &border_word;
        dma_channel_set_trans_count(dma_left, margin_words, false);
        dma_channel_set_read_addr(dma_left, margin, false);
        dma_channel_set_trans_count(dma_right, margin_words, false);
        dma_channel_set_read_addr(dma_right, margin, false);
    }
}

static inline void __not_in_flash_func(start_line)(void) {
    dma_channel_start(margin_words ? dma_left : dma_ch);
}

static void arm_dma_first_line(void) {
    scanline = 0;
    load_line(0);
}

static void set_pixel_clock(pio_sm_config *c) {
    const uint32_t divider = vga_clock_divider_256(PICOM8_SYS_CLOCK_KHZ);
    sm_config_set_clkdiv_int_frac(c, (uint16_t)(divider >> 8),
                                 (uint8_t)(divider & 255u));
}

// ---------------------------------------------------------------------
// DMA obsluha — srdce generátoru. Běží z RAM (žádné XIP stally z flash).
// ---------------------------------------------------------------------
static void __not_in_flash_func(dma_handler)(void) {
    dma_hw->ints0 = 1u << irq_channel();     // potvrdit IRQ
    if (++scanline >= VGA_V_ACTIVE) {        // konec aktivní části -> zpět
        scanline = 0;
        ++frame_count;
    }
    load_line(scanline);
    start_line();
}

// ---------------------------------------------------------------------
// Nahraje PIO programy, nastaví SM a rozjede DMA.
// Nesmí nic "claimovat" ani registrovat IRQ handler, to je jednorázově
// ve vga_init().
// ---------------------------------------------------------------------
static void vga_start(void) {
    pio_clear_instruction_memory(pio);

    // Patch RGB delays only while stopped; all SMs fit in 30 PIO slots.
    uint off_hs  = pio_add_program(pio, &hsync_program);
    uint off_vs  = pio_add_program(pio, &vsync_program);
    off_rgb = pio_add_program(pio, &RGB_PROGRAM);
    pio->instr_mem[off_rgb + 5] = pio_encode_mov(pio_x, pio_y) |
        pio_encode_delay(vga_rgb_delay_fine(scan_width(), win_scale));
    pio->instr_mem[off_rgb + 6] = pio_encode_out(pio_pins, PIN_RGB_COUNT) |
        pio_encode_delay(win_scale - (PIN_RGB_COUNT == 6 ? 3u : 2u));

    // --- hsync: XGA pixel clock, sideset GPIO6/8 ---
    pio_sm_config c = hsync_program_get_default_config(off_hs);
    sm_config_set_sideset_pins(&c, PIN_HSYNC);
    set_pixel_clock(&c);
    pio_sm_set_consecutive_pindirs(pio, sm_hs, PIN_HSYNC, 1, true);
    pio_sm_init(pio, sm_hs, off_hs, &c);

    // --- vsync: same pixel clock and divider phase ---
    c = vsync_program_get_default_config(off_vs);
#if PICOM8_VGA_SYNC_COMPOSITE
    sm_config_set_sideset_pins(&c, PIN_HSYNC);
#else
    sm_config_set_sideset_pins(&c, PIN_VSYNC);
    pio_sm_set_consecutive_pindirs(pio, sm_vs, PIN_VSYNC, 1, true);
#endif
    set_pixel_clock(&c);
    pio_sm_init(pio, sm_vs, off_vs, &c);
#if !PICOM8_VGA_SYNC_COMPOSITE
    pio_sm_set_pins_with_mask(pio, sm_vs, 1u << PIN_VSYNC, 1u << PIN_VSYNC);
#endif

    // --- rgb: one PIO cycle per output pixel, autopull 32 ---
    c = RGB_CONFIG(off_rgb);
    sm_config_set_out_pins(&c, PIN_RGB_BASE, PIN_RGB_COUNT);
    sm_config_set_out_shift(&c, true, true, 32);   // shift right, autopull
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    set_pixel_clock(&c);
    pio_sm_set_consecutive_pindirs(pio, sm_rgb, PIN_RGB_BASE, PIN_RGB_COUNT,
                                   true);
    pio_sm_init(pio, sm_rgb, off_rgb, &c);

    // --- přednabití registrů (místo pull instrukcí v programech) ---
    pio_sm_put_blocking(pio, sm_hs, VGA_H_ACTIVE + VGA_H_FRONT - 2u);
    pio_sm_exec(pio, sm_hs, pio_encode_pull(false, true));

    pio_sm_put_blocking(pio, sm_vs, VGA_V_ACTIVE - 1u);
    pio_sm_exec(pio, sm_vs, pio_encode_pull(false, true));

    prime_rgb();

    // --- DMA: fb -> rgb TX FIFO, jeden řádek na přenos ---
    // With margins: left -> row -> right, chained; IRQ after the last one.
    const uint dreq = pio_get_dreq(pio, sm_rgb, true);
    dma_channel_config dc = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_dreq(&dc, dreq);
    if (margin_words) channel_config_set_chain_to(&dc, dma_right);
    dma_channel_configure(dma_ch, &dc, &pio->txf[sm_rgb],
                          scanline_ptr(0), win_words, false);
    dma_channel_set_irq0_enabled(dma_ch, !margin_words);

    dma_channel_config mc = dma_channel_get_default_config(dma_left);
    channel_config_set_transfer_data_size(&mc, DMA_SIZE_32);
    channel_config_set_read_increment(&mc, false);
    channel_config_set_write_increment(&mc, false);
    channel_config_set_dreq(&mc, dreq);
    channel_config_set_chain_to(&mc, dma_ch);
    dma_channel_configure(dma_left, &mc, &pio->txf[sm_rgb],
                          &border_word, VGA_MARGIN_WORDS, false);
    dma_channel_set_irq0_enabled(dma_left, false);
    mc = dma_channel_get_default_config(dma_right);
    channel_config_set_transfer_data_size(&mc, DMA_SIZE_32);
    channel_config_set_read_increment(&mc, false);
    channel_config_set_write_increment(&mc, false);
    channel_config_set_dreq(&mc, dreq);
    dma_channel_configure(dma_right, &mc, &pio->txf[sm_rgb],
                          &border_word, VGA_MARGIN_WORDS, false);
    dma_channel_set_irq0_enabled(dma_right, margin_words != 0);

    // --- start: naplnit FIFO prvním řádkem, pak SM současně ---
    arm_dma_first_line();
    start_line();
    suspended = 0;
    pio_enable_sm_mask_in_sync(pio,
        (1u << sm_hs) | (1u << sm_vs) | (1u << sm_rgb));
}

// Aborting a chained channel may trigger its successor (RP2040-E13), so
// interrupts go off first and the chain is aborted in its own order.
static void stop_dma(void) {
    const int ch[3] = { dma_left, dma_ch, dma_right };
    for (int i = 0; i < 3; ++i) dma_channel_set_irq0_enabled(ch[i], false);
    for (int i = 0; i < 3; ++i) dma_channel_abort(ch[i]);
    for (int i = 0; i < 3; ++i) dma_hw->ints0 = 1u << ch[i];
}

static void vga_stop(void) {
    irq_set_enabled(DMA_IRQ_0, false);
    stop_dma();

    uint32_t sm_mask = (1u << sm_hs) | (1u << sm_vs) | (1u << sm_rgb);
    pio_set_sm_mask_enabled(pio, sm_mask, false);
    pio_sm_clear_fifos(pio, sm_rgb);
    pio_restart_sm_mask(pio, sm_mask);
}

// ---------------------------------------------------------------------
void vga_init(vga_scale_t scale) {
    (void)scale;
    update_margins();
    build_line_map();

    // --- piny patří PIO ---
    for (uint p = PIN_RGB_BASE; p <= PIN_HSYNC; ++p) pio_gpio_init(pio, p);
#if PICOM8_VGA_SYNC_INVERT
    gpio_set_outover(PIN_HSYNC, GPIO_OVERRIDE_INVERT);
#endif
#if !PICOM8_VGA_SYNC_COMPOSITE
    pio_gpio_init(pio, PIN_VSYNC);
#elif defined(PIN_VSYNC)
    // Deska má VGA 14 vyvedený, ale kombinovaný sync ho nepotřebuje.
    // Jako vstup nechá pin volný pro PWM zvuk.
    gpio_init(PIN_VSYNC);
    gpio_set_dir(PIN_VSYNC, GPIO_IN);
    gpio_disable_pulls(PIN_VSYNC);
#endif

    scale_mode = VGA_SCALE_FULL;
    dma_ch = dma_claim_unused_channel(true);
    dma_left = dma_claim_unused_channel(true);
    dma_right = dma_claim_unused_channel(true);

    irq_set_exclusive_handler(DMA_IRQ_0, dma_handler);
    irq_set_priority(DMA_IRQ_0, PICOM8_VGA_DMA_IRQ_PRIORITY);
    vga_start();
    irq_set_enabled(DMA_IRQ_0, true);
}

// ---------------------------------------------------------------------
void vga_set_scale(vga_scale_t scale) {
    (void)scale;
}

void vga_get_window(uint16_t *x, uint16_t *y, uint16_t *w, uint16_t *h,
                    uint8_t *scale) {
    if (x) *x = win_x;
    if (y) *y = win_y;
    if (w) *w = win_w;
    if (h) *h = win_h;
    if (scale) *scale = win_scale;
}

static void apply_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                         uint8_t scale) {
    if (x == win_x && y == win_y && w == win_w && h == win_h &&
        scale == win_scale && mapped_scanlines == scanlines_active())
        return;

    const int restart = dma_ch >= 0 && !suspended;
    if (restart) vga_stop();
    win_x = x;
    win_y = y;
    win_w = w;
    win_h = h;
    win_scale = scale;
    win_words = (uint16_t)(w / 4u);
    update_margins();
    build_line_map();

    // Restore pixel timing, centering and DMA width as one stopped update.
    if (restart) {
        vga_start();
        irq_set_enabled(DMA_IRQ_0, true);
    }
}

// Menu kreslí přes celý framebuffer, takže na jeho dobu platí plný výřez.
// Co si stroj mezitím nastaví, se jen zapamatuje a projeví se po zavření.
void vga_menu_view(int active) {
    if (active) {
        if (menu_view) return;
        saved_x = win_x;
        saved_y = win_y;
        saved_w = win_w;
        saved_h = win_h;
        saved_scale = win_scale;
        menu_view = 1;
        update_border_word();
        apply_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
        return;
    }
    if (!menu_view) return;
    menu_view = 0;
    update_border_word();
    apply_window(saved_x, saved_y, saved_w, saved_h, saved_scale);
}

void vga_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    uint8_t scale) {
    if (scale != VGA_DEFAULT_SCALE && scale != VGA_ZOOM_SCALE) return;
    if ((x & 3u) || (w & 3u) || w == 0 || h == 0) return;
    if (x + w > VGA_FB_W || y + h > VGA_FB_H) return;
    if ((uint32_t)w * scale > VGA_H_ACTIVE) return;
    if ((uint32_t)h * scale > VGA_V_ACTIVE) return;

    if (menu_view) {                // projeví se po zavření menu
        saved_x = x;
        saved_y = y;
        saved_w = w;
        saved_h = h;
        saved_scale = scale;
        return;
    }
    apply_window(x, y, w, h, scale);
}


vga_scale_t vga_get_scale(void) { return scale_mode; }

#if PICOM8_ENABLE_SCANLINES
void vga_set_scanlines(int enabled) {
    scanlines_enabled = enabled != 0;
    // Changes made in a menu take effect when its saved machine view is
    // restored. Rebuild even if its geometry matches the full menu view.
    if (!menu_view) apply_window(win_x, win_y, win_w, win_h, win_scale);
}

int vga_get_scanlines(void) { return scanlines_enabled; }
#endif

void vga_suspend(void) {
    if (dma_ch < 0 || suspended) return;

    const uint32_t rgb_mask = PIN_RGB_MASK;
    gpio_put_masked(rgb_mask, 0);
    gpio_set_dir_out_masked(rgb_mask);
    gpio_set_function_masked(rgb_mask, GPIO_FUNC_SIO);

    irq_set_enabled(DMA_IRQ_0, false);
    pio_sm_set_enabled(pio, sm_rgb, false);
    stop_dma();
    pio_sm_clear_fifos(pio, sm_rgb);
    pio_sm_restart(pio, sm_rgb);
    suspended = 1;
}

void vga_resume(void) {
    if (dma_ch < 0 || !suspended) return;

    prime_rgb();
    arm_dma_first_line();

    pio_interrupt_clear(pio, 2);
    while (!pio_interrupt_get(pio, 2)) tight_loop_contents();
    pio_interrupt_clear(pio, 2);
    pio_interrupt_clear(pio, 1);

    const uint32_t rgb_mask = PIN_RGB_MASK;
    dma_channel_set_irq0_enabled(irq_channel(), true);
    irq_set_enabled(DMA_IRQ_0, true);
    start_line();
    gpio_set_function_masked(rgb_mask, GPIO_FUNC_PIO0);
    pio_sm_set_enabled(pio, sm_rgb, true);
    suspended = 0;
}

void vga_resync(void) {
    if (dma_ch < 0 || suspended) return;
    vga_stop();
    vga_start();
    irq_set_enabled(DMA_IRQ_0, true);
}

void vga_set_border(uint8_t color) {
    if (color == border_color) return;
    border_color = color;
    update_border_word();
}

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }

void vga_clear(uint8_t color) {
    for (int y = 0; y < VGA_FB_H; ++y)
        for (int x = 0; x < VGA_FB_W; ++x)
            fb[y][x] = color;
}

uint32_t vga_frame_count(void) { return frame_count; }
