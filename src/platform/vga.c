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
#define RGBW_PROGRAM     rgbw8_program
#define RGBW_CONFIG      rgbw8_program_get_default_config
#define WIDE_PIXELS_PER_WORD 4u
#else
#define RGB_PROGRAM      rgb_program
#define RGB_CONFIG       rgb_program_get_default_config
#define RGBW_PROGRAM     rgbw_program
#define RGBW_CONFIG      rgbw_program_get_default_config
#define WIDE_PIXELS_PER_WORD 5u     // 6-bit pixels packed, autopull at 30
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
// Black row for scanline gaps; as wide as the wide scanout.
static uint8_t black_line[VGA_WIDE_W] __attribute__((aligned(4)));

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
// Wide margins: 16 pixels (RGB332) or 15 (RGB222, 5 per word) per side,
// 22-24 XGA pixels like the 3x view's 24.
#define VGA_WIDE_MARGIN_WORDS (WIDE_PIXELS_PER_WORD == 5u ? 3u : 4u)
static uint16_t margin_words;       // 0 or VGA_MARGIN_WORDS for this window
static volatile uint32_t border_word;   // four border pixels, read by DMA
static uint8_t  border_color;       // machine border, black during menus
static volatile uint32_t scanline;      // 0..767, řádek právě armovaný do DMA
static volatile uint32_t frame_count;
#define VGA_VSYNC_IRQ (VGA_PIO == pio0 ? PIO0_IRQ_0 : PIO1_IRQ_0)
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

// Wide scanout: the active line source, the one wished during menus, and
// the two rows prepared ahead (slot = row parity).
static vga_wide_line_fn wide_line, saved_wide_line;
static const uint8_t *wide_buf[2];
static int16_t wide_row[2] = { -1, -1 };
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
    if (src_line == SVGA_BLACK_ROW) return black_line;
    if (wide_line) {
        const unsigned slot = src_line & 1u;
        return wide_row[slot] == (int16_t)src_line ? wide_buf[slot] : black_line;
    }
    return &fb[src_line][win_x];
}

#if WIDE_PIXELS_PER_WORD == 5u
#include "vga_wide_pack.h"
#endif

// A wide row rendered by the machine but not yet packed (RGB222), and the
// half to pack next.
static int16_t pending_row = -1;
static uint8_t *pending_line;
static uint8_t pending_half;

static inline void __not_in_flash_func(publish_wide)(int16_t row, uint8_t *line) {
    wide_buf[row & 1] = line;
    wide_row[row & 1] = row;
}

// One step per scanline interrupt, so no interrupt outlasts a line (a late
// line would keep colour on the pins into blanking and lose sync): render
// the row that scanline y shows, then (RGB222) pack it in two halves in
// the next two interrupts. Called 3 lines ahead: rows repeat on 3 lines,
// so the buffer being rewritten held the row that finished a line earlier,
// and the packed row is ready when its first line is loaded.
static inline void __not_in_flash_func(prepare_wide)(uint32_t y) {
#if WIDE_PIXELS_PER_WORD == 5u
    if (pending_row >= 0) {
        vga_pack_wide(pending_line, pending_half);
        if (++pending_half == 2u) {
            publish_wide(pending_row, pending_line);
            pending_row = -1;
        }
        return;
    }
#endif
    const uint16_t src_line = line_map[y];
    if (src_line == SVGA_BLACK_ROW) return;
    const unsigned slot = src_line & 1u;
    if (wide_row[slot] == (int16_t)src_line) return;
    wide_row[slot] = -1;
    uint8_t *line = (uint8_t *)wide_line(src_line);
#if WIDE_PIXELS_PER_WORD == 5u
    pending_row = (int16_t)src_line;
    pending_line = line;
    pending_half = 0;
#else
    publish_wide((int16_t)src_line, line);
#endif
}

// Outside the interrupt (scanout start): render and pack at once.
static void prepare_wide_now(uint32_t y) {
    const uint16_t src_line = line_map[y];
    if (src_line == SVGA_BLACK_ROW) return;
    uint8_t *line = (uint8_t *)wide_line(src_line);
#if WIDE_PIXELS_PER_WORD == 5u
    vga_pack_wide(line, 0);
    vga_pack_wide(line, 1);
#endif
    publish_wide((int16_t)src_line, line);
}

// Pixels clocked out per line: the window plus the border margins.
static uint16_t scan_width(void) {
    if (wide_line)
        return (uint16_t)(VGA_WIDE_W + 2u * WIDE_PIXELS_PER_WORD * margin_words);
    return (uint16_t)(win_w + 8u * margin_words);
}

static int irq_channel(void) { return margin_words ? dma_right : dma_ch; }

static void update_margins(void) {
    if (wide_line) {                // (640 + 30 or 32) * 1.5 = 1005 or 1008
        margin_words = VGA_WIDE_MARGIN_WORDS;
        return;
    }
    margin_words = (uint32_t)(win_w + 8u * VGA_MARGIN_WORDS) * win_scale <= VGA_H_ACTIVE
        ? VGA_MARGIN_WORDS : 0u;
}

static void update_border_word(void) {
    uint8_t c = menu_view ? 0u : border_color;
    // Wide RGB222 words hold five packed pixels.
    border_word = (wide_line && WIDE_PIXELS_PER_WORD == 5u)
        ? 0x01041041u * (c & 63u) : 0x01010101u * c;
}

// Který řádek framebufferu se objeví na kterém řádku SVGA.
static void build_line_map(void) {
    mapped_scanlines = scanlines_active();
    vga_build_line_map(line_map, VGA_V_ACTIVE, win_y, win_h, win_scale,
                       mapped_scanlines);
}

static uint32_t rgb_delay_loops(void) {
    return wide_line ? vga_rgb_delay_loops_wide(scan_width())
                     : vga_rgb_delay_loops(scan_width(), win_scale);
}

static uint32_t rgb_delay_fine(void) {
    return wide_line ? vga_rgb_delay_fine_wide(scan_width())
                     : vga_rgb_delay_fine(scan_width(), win_scale);
}

// Y counts pixels, or pixel pairs in the wide programs.
static void prime_rgb(void) {
    vga_prime_rgb_registers(pio, sm_rgb, off_rgb, rgb_delay_loops(),
                            wide_line ? scan_width() / 2u : scan_width());
}

// Load one line into the channels without starting them.
// Scanline gaps (black rows) keep black margins too.
static const uint32_t black_word = 0;

static inline void __not_in_flash_func(load_line)(uint32_t y) {
    const uint8_t *row = scanline_ptr(y);
    dma_channel_set_trans_count(dma_ch, wide_line ? VGA_WIDE_W / WIDE_PIXELS_PER_WORD
                                                  : win_words, false);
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
    if (wide_line) {                // the first row; the IRQ stays ahead
        wide_row[0] = wide_row[1] = -1;
        pending_row = -1;
        prepare_wide_now(0);
        if (line_map[0] == SVGA_BLACK_ROW) prepare_wide_now(1);
    }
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
    // Wide rows are prepared three lines ahead, while this one is sent.
    if (wide_line) {
        uint32_t ahead = scanline + 3u;
        prepare_wide(ahead >= VGA_V_ACTIVE ? ahead - VGA_V_ACTIVE : ahead);
    }
}

// ---------------------------------------------------------------------
// Nahraje PIO programy, nastaví SM a rozjede DMA.
// Nesmí nic "claimovat" ani registrovat IRQ handler, to je jednorázově
// ve vga_init().
// ---------------------------------------------------------------------
static void stop_dma(void);

// Vertical sync (PIO IRQ2), after all active lines. The DMA must have armed
// row 0 and the RGB SM must wait for IRQ1. If an IRQ was held off for a
// whole line, RGB missed one line start and the picture stays a line late
// for good: the last row shows at the top of a full-height (PMD 85) view.
// Realign both while the screen is blank (35 lines).
static void __not_in_flash_func(vsync_handler)(void) {
    pio_interrupt_clear(pio, 2);
    if (suspended || dma_ch < 0) return;
    if (scanline == 0 && pio_sm_get_pc(pio, sm_rgb) == off_rgb + 1u) return;

    pio_sm_set_enabled(pio, sm_rgb, false);
    if (scanline >= VGA_V_ACTIVE / 2u) ++frame_count;   // late: no wrap yet
    stop_dma();
    prime_rgb();
    arm_dma_first_line();
    pio_interrupt_clear(pio, 1);
    dma_channel_set_irq0_enabled(irq_channel(), true);
    start_line();
    pio_sm_set_enabled(pio, sm_rgb, true);
}

static void vga_start(void) {
    pio_clear_instruction_memory(pio);

    // Patch RGB delays only while stopped. With the wide program the three
    // SMs fill all 32 PIO slots; its pixel timing is fixed (2 + 1 clocks).
    uint off_hs  = pio_add_program(pio, &hsync_program);
    uint off_vs  = pio_add_program(pio, &vsync_program);
    off_rgb = pio_add_program(pio, wide_line ? &RGBW_PROGRAM : &RGB_PROGRAM);
    pio->instr_mem[off_rgb + 5] = pio_encode_mov(pio_x, pio_y) |
        pio_encode_delay(rgb_delay_fine());
    if (!wide_line)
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
    c = wide_line ? RGBW_CONFIG(off_rgb) : RGB_CONFIG(off_rgb);
    sm_config_set_out_pins(&c, PIN_RGB_BASE, PIN_RGB_COUNT);
    // Shift right, autopull; wide RGB222 words carry 5 x 6 bits.
    sm_config_set_out_shift(&c, true, true,
                            wide_line ? WIDE_PIXELS_PER_WORD * PIN_RGB_COUNT : 32u);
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
                          black_line, win_words, false);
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
    // A flag left by the stopped SMs would count a line twice: a stale IRQ0
    // makes vsync skip one, a stale IRQ1 starts an RGB line out of turn.
    pio->irq = 0x07u;
    irq_set_enabled(VGA_VSYNC_IRQ, true);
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
    irq_set_enabled(VGA_VSYNC_IRQ, false);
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
    irq_set_exclusive_handler(VGA_VSYNC_IRQ, vsync_handler);
    irq_set_priority(VGA_VSYNC_IRQ, PICOM8_VGA_DMA_IRQ_PRIORITY);
    pio_set_irq0_source_enabled(pio, pis_interrupt2, true);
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
                         uint8_t scale, vga_wide_line_fn wide) {
    if (x == win_x && y == win_y && w == win_w && h == win_h &&
        scale == win_scale && mapped_scanlines == scanlines_active() &&
        wide == wide_line)
        return;

    const int restart = dma_ch >= 0 && !suspended;
    if (restart) vga_stop();
    wide_line = wide;
    wide_row[0] = wide_row[1] = -1;
    pending_row = -1;
    win_x = x;
    win_y = y;
    win_w = w;
    win_h = h;
    win_scale = scale;
    win_words = (uint16_t)(w / 4u);
    update_margins();
    update_border_word();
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
        saved_wide_line = wide_line;
        menu_view = 1;
        update_border_word();
        apply_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE, NULL);
        return;
    }
    if (!menu_view) return;
    menu_view = 0;
    update_border_word();
    apply_window(saved_x, saved_y, saved_w, saved_h, saved_scale, saved_wide_line);
}

void vga_set_wide(vga_wide_line_fn line) {
    if (menu_view) {                // takes effect when the menu closes
        saved_wide_line = line;
        return;
    }
    apply_window(win_x, win_y, win_w, win_h, win_scale, line);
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
    apply_window(x, y, w, h, scale, wide_line);
}


vga_scale_t vga_get_scale(void) { return scale_mode; }

#if PICOM8_ENABLE_SCANLINES
void vga_set_scanlines(int enabled) {
    scanlines_enabled = enabled != 0;
    // Changes made in a menu take effect when its saved machine view is
    // restored. Rebuild even if its geometry matches the full menu view.
    if (!menu_view) apply_window(win_x, win_y, win_w, win_h, win_scale, wide_line);
}

int vga_get_scanlines(void) { return scanlines_enabled; }
#endif

void vga_suspend(void) {
    if (dma_ch < 0 || suspended) return;

    const uint32_t rgb_mask = PIN_RGB_MASK;
    gpio_put_masked(rgb_mask, 0);
    gpio_set_dir_out_masked(rgb_mask);
    gpio_set_function_masked(rgb_mask, GPIO_FUNC_SIO);

    irq_set_enabled(VGA_VSYNC_IRQ, false);  // vga_resume polls IRQ2 itself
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
    irq_set_enabled(VGA_VSYNC_IRQ, true);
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
