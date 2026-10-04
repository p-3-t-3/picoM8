// =====================================================================
// vga.c — implementace SVGA scanline generátoru (viz vga.h)
// ---------------------------------------------------------------------
// Framebuffer drží nativních 320x256 pixelů strojů. PIO/DMA jej při
// scanoutu zvětší 2x do SVGA aktivní oblasti 800x600 s černými okraji.
//
// sysclk nastavuje volající (main setup) PŘED vga_init().
// =====================================================================
#include "vga.h"

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "vga.pio.h"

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
#define RGB3X_PROGRAM    rgb8_3x_program
#define RGB_CONFIG       rgb8_program_get_default_config
#define RGB3X_CONFIG     rgb8_3x_program_get_default_config
#else
#define RGB_PROGRAM      rgb_program
#define RGB3X_PROGRAM    rgb3x_program
#define RGB_CONFIG       rgb_program_get_default_config
#define RGB3X_CONFIG     rgb3x_program_get_default_config
#endif

#define VGA_PIO        pio0
#define SVGA_ACTIVE_W  800u
#define SVGA_ACTIVE_H  600u
// Značka černého řádku v line_map. Řádky framebufferu jsou 0..255, proto
// line_map musí být širší než uint8_t.
#define SVGA_BLACK_ROW 0xFFFFu
#define SVGA_PIXEL_CLOCK_KHZ 40000u
#define SVGA_RGB_CLOCK_KHZ   (SVGA_PIXEL_CLOCK_KHZ * 2u)

#ifndef PICOM8_SYS_CLOCK_KHZ
#define PICOM8_SYS_CLOCK_KHZ (F_CPU / 1000u)
#endif

#ifndef PICOM8_VGA_SYNC_COMPOSITE
#define PICOM8_VGA_SYNC_COMPOSITE 0
#endif

// Sync bývá u VGA aktivní v jedničce, u kombinovaného CSYNC na RGB
// monitor naopak v nule. Inverze se dělá až na pinu, PIO se nemění.
#ifndef PICOM8_VGA_SYNC_INVERT
#define PICOM8_VGA_SYNC_INVERT 0
#endif

#if PICOM8_VGA_RGB_BITS == 8 && !PICOM8_VGA_SYNC_COMPOSITE
#error "8bitova RGB deska ma jen CSYNC: nastav PICOM8_VGA_SYNC_COMPOSITE=1"
#endif

#ifndef PICOM8_VGA_DMA_IRQ_PRIORITY
#define PICOM8_VGA_DMA_IRQ_PRIORITY 2
#endif

#if PICOM8_SYS_CLOCK_KHZ < SVGA_RGB_CLOCK_KHZ
#error "SVGA scanout requires PICOM8_SYS_CLOCK_KHZ >= 80000"
#endif

// Framebuffer. Řádek zarovnaný na 4 B kvůli 32bit DMA čtení.
static uint8_t fb[VGA_FB_H][VGA_FB_W] __attribute__((aligned(4)));
static uint8_t black_line[VGA_FB_W] __attribute__((aligned(4)));

static PIO  pio   = VGA_PIO;
static uint sm_hs = 0, sm_vs = 1, sm_rgb = 2;
static uint off_rgb;
static int  dma_ch = -1;
static volatile uint32_t scanline;      // 0..599, řádek právě armovaný do DMA
static volatile uint32_t frame_count;
static volatile int suspended;
static vga_scale_t scale_mode = VGA_SCALE_FULL;
static uint16_t line_map[SVGA_ACTIVE_H];

// Scanovaný výřez framebufferu; výchozí je celý framebuffer dvojnásobně.
static uint16_t win_x, win_y;
static uint16_t win_w = VGA_FB_W, win_h = VGA_FB_H;
static uint8_t  win_scale = 2;
static uint16_t win_words = VGA_FB_W / 4;

// Menu potřebuje celý framebuffer; přání stroje se zatím jen zapamatuje.
static int menu_view;
static uint16_t saved_x, saved_y, saved_w = VGA_FB_W, saved_h = VGA_FB_H;
static uint8_t  saved_scale = 2;

static inline const uint8_t *scanline_ptr(uint32_t y) {
    const uint16_t src_line = line_map[y];
    return (src_line == SVGA_BLACK_ROW) ? black_line : &fb[src_line][win_x];
}

// Který řádek framebufferu se objeví na kterém řádku SVGA.
static void build_line_map(void) {
    const uint32_t image_h = (uint32_t)win_h * win_scale;
    const uint32_t top = (SVGA_ACTIVE_H - image_h) / 2u;

    for (uint32_t y = 0; y < SVGA_ACTIVE_H; ++y) {
        if (y < top || y >= top + image_h)
            line_map[y] = SVGA_BLACK_ROW;
        else
            line_map[y] = (uint16_t)(win_y + (y - top) / win_scale);
    }
}

static void prime_rgb(void) {
    pio_sm_clear_fifos(pio, sm_rgb);
    pio_sm_restart(pio, sm_rgb);
    pio_sm_exec(pio, sm_rgb, pio_encode_jmp(off_rgb));
    pio_sm_put_blocking(pio, sm_rgb, win_w - 1);   // pixelů na řádek - 1
    pio_sm_exec(pio, sm_rgb, pio_encode_pull(false, true));
    pio_sm_exec(pio, sm_rgb, pio_encode_out(pio_y, 32));
}

static void arm_dma_first_line(void) {
    scanline = 0;
    dma_channel_set_trans_count(dma_ch, win_words, false);
    dma_channel_set_read_addr(dma_ch, scanline_ptr(0), false);
}

static void set_clkdiv_khz(pio_sm_config *c, uint32_t target_khz) {
    const uint32_t sys_khz = (uint32_t)PICOM8_SYS_CLOCK_KHZ;
    uint32_t div_int = sys_khz / target_khz;
    uint32_t rem = sys_khz % target_khz;
    uint32_t div_frac = (rem * 256u + target_khz / 2u) / target_khz;

    if (div_frac >= 256u) {
        ++div_int;
        div_frac = 0;
    }
    if (div_int == 0) div_int = 1;

    sm_config_set_clkdiv_int_frac(c, (uint16_t)div_int, (uint8_t)div_frac);
}

// ---------------------------------------------------------------------
// DMA obsluha — srdce generátoru. Běží z RAM (žádné XIP stally z flash).
// ---------------------------------------------------------------------
static void __not_in_flash_func(dma_handler)(void) {
    dma_hw->ints0 = 1u << dma_ch;            // potvrdit IRQ
    if (++scanline >= SVGA_ACTIVE_H) {       // konec aktivní části -> zpět
        scanline = 0;
        ++frame_count;
    }
    dma_channel_set_trans_count(dma_ch, win_words, false);
    dma_channel_set_read_addr(dma_ch, scanline_ptr(scanline), true);
}

// ---------------------------------------------------------------------
// Nahraje PIO programy, nastaví SM a rozjede DMA.
// Nesmí nic "claimovat" ani registrovat IRQ handler, to je jednorázově
// ve vga_init().
// ---------------------------------------------------------------------
static void vga_start(void) {
    pio_clear_instruction_memory(pio);

    // Do PIO se vejde jen jeden RGB program, nahraje se ten podle zvětšení.
    uint off_hs  = pio_add_program(pio, &hsync_program);
    uint off_vs  = pio_add_program(pio, &vsync_program);
    off_rgb = pio_add_program(pio, (win_scale == 3) ? &RGB3X_PROGRAM
                                                    : &RGB_PROGRAM);

    // --- hsync: SVGA pixel clock 40 MHz, sideset GPIO6 ---
    pio_sm_config c = hsync_program_get_default_config(off_hs);
    sm_config_set_sideset_pins(&c, PIN_HSYNC);
    set_clkdiv_khz(&c, SVGA_PIXEL_CLOCK_KHZ);
    pio_sm_set_consecutive_pindirs(pio, sm_hs, PIN_HSYNC, 1, true);
    pio_sm_init(pio, sm_hs, off_hs, &c);

    // --- vsync: SVGA pixel clock 40 MHz ---
    c = vsync_program_get_default_config(off_vs);
#if PICOM8_VGA_SYNC_COMPOSITE
    sm_config_set_sideset_pins(&c, PIN_HSYNC);
#else
    sm_config_set_sideset_pins(&c, PIN_VSYNC);
    pio_sm_set_consecutive_pindirs(pio, sm_vs, PIN_VSYNC, 1, true);
#endif
    set_clkdiv_khz(&c, SVGA_PIXEL_CLOCK_KHZ);
    pio_sm_init(pio, sm_vs, off_vs, &c);
#if !PICOM8_VGA_SYNC_COMPOSITE
    pio_sm_set_pins_with_mask(pio, sm_vs, 0, 1u << PIN_VSYNC);
#endif

    // --- rgb: 80 MHz PIO instrukce, out GP0.., autopull 32 ---
    c = (win_scale == 3) ? RGB3X_CONFIG(off_rgb) : RGB_CONFIG(off_rgb);
    sm_config_set_out_pins(&c, PIN_RGB_BASE, PIN_RGB_COUNT);
    sm_config_set_out_shift(&c, true, true, 32);   // shift right, autopull
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    set_clkdiv_khz(&c, SVGA_RGB_CLOCK_KHZ);
    pio_sm_set_consecutive_pindirs(pio, sm_rgb, PIN_RGB_BASE, PIN_RGB_COUNT,
                                   true);
    pio_sm_init(pio, sm_rgb, off_rgb, &c);

    // --- přednabití registrů (místo pull instrukcí v programech) ---
    pio_sm_put_blocking(pio, sm_hs, 838);          // 840 - 2
    pio_sm_exec(pio, sm_hs, pio_encode_pull(false, true));

    pio_sm_put_blocking(pio, sm_vs, 599);          // 600 - 1
    pio_sm_exec(pio, sm_vs, pio_encode_pull(false, true));

    prime_rgb();

    // --- DMA: fb -> rgb TX FIFO, jeden řádek na přenos ---
    dma_channel_config dc = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    channel_config_set_dreq(&dc, pio_get_dreq(pio, sm_rgb, true));
    dma_channel_configure(dma_ch, &dc, &pio->txf[sm_rgb],
                          scanline_ptr(0), win_words, false);
    dma_channel_set_irq0_enabled(dma_ch, true);

    // --- start: naplnit FIFO prvním řádkem, pak SM současně ---
    arm_dma_first_line();
    dma_channel_start(dma_ch);
    suspended = 0;
    pio_enable_sm_mask_in_sync(pio,
        (1u << sm_hs) | (1u << sm_vs) | (1u << sm_rgb));
}

static void vga_stop(void) {
    irq_set_enabled(DMA_IRQ_0, false);
    dma_channel_set_irq0_enabled(dma_ch, false);
    dma_channel_abort(dma_ch);
    dma_hw->ints0 = 1u << dma_ch;

    uint32_t sm_mask = (1u << sm_hs) | (1u << sm_vs) | (1u << sm_rgb);
    pio_set_sm_mask_enabled(pio, sm_mask, false);
    pio_sm_clear_fifos(pio, sm_rgb);
    pio_restart_sm_mask(pio, sm_mask);
}

// ---------------------------------------------------------------------
void vga_init(vga_scale_t scale) {
    (void)scale;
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
        scale == win_scale)
        return;

    win_x = x;
    win_y = y;
    win_w = w;
    win_h = h;
    win_scale = scale;
    win_words = (uint16_t)(w / 4u);
    build_line_map();

    // Jiný RGB program i jiný počet pixelů na řádek: generátor se musí
    // rozjet znovu.
    if (dma_ch >= 0 && !suspended) {
        vga_stop();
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
        apply_window(0, 0, VGA_FB_W, VGA_FB_H, 2);
        return;
    }
    if (!menu_view) return;
    menu_view = 0;
    apply_window(saved_x, saved_y, saved_w, saved_h, saved_scale);
}

void vga_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                    uint8_t scale) {
    if (scale != 2 && scale != 3) return;
    if ((x & 3u) || (w & 3u) || w == 0 || h == 0) return;
    if (x + w > VGA_FB_W || y + h > VGA_FB_H) return;
    if ((uint32_t)w * scale > SVGA_ACTIVE_W) return;
    if ((uint32_t)h * scale > SVGA_ACTIVE_H) return;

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

void vga_suspend(void) {
    if (dma_ch < 0 || suspended) return;

    const uint32_t rgb_mask = PIN_RGB_MASK;
    gpio_put_masked(rgb_mask, 0);
    gpio_set_dir_out_masked(rgb_mask);
    gpio_set_function_masked(rgb_mask, GPIO_FUNC_SIO);

    irq_set_enabled(DMA_IRQ_0, false);
    dma_channel_set_irq0_enabled(dma_ch, false);
    pio_sm_set_enabled(pio, sm_rgb, false);
    dma_channel_abort(dma_ch);
    dma_hw->ints0 = 1u << dma_ch;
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
    dma_channel_set_irq0_enabled(dma_ch, true);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_channel_start(dma_ch);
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

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }

void vga_clear(uint8_t color) {
    for (int y = 0; y < VGA_FB_H; ++y)
        for (int x = 0; x < VGA_FB_W; ++x)
            fb[y][x] = color;
}

uint32_t vga_frame_count(void) { return frame_count; }
