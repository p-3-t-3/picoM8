#include "sordm5.h"
#include "../../core/hot_sections.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../cpu/z80/z80.h"
#include "../../devices/z80ctc.h"

#include <stdlib.h>
#include <string.h>

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
#define SORDM5_AUDIO_RESET() \
    do { sn76489_reset(); sn76489_set_clock(SORDM5_PSG_HZ); } while (0)
#if defined(SORDM5_TIMED_AUDIO) && SORDM5_TIMED_AUDIO
// libretro renders PSG samples in step with the CPU: tell it how far the
// frame has got before the write. The RP2040/Pi audio runs in real time
// and needs none of this, so the hot loop there stays untouched.
#include "retro_audio.h"
static int frame_tstates;
#define SORDM5_AUDIO_WRITE(value) do { \
        retro_audio_psg_sync((uint32_t)frame_tstates, SORDM5_CPU_HZ); \
        sn76489_write(value); \
    } while (0)
#define SORDM5_AUDIO_MARK(cycles) (frame_tstates = (cycles))
#else
#define SORDM5_AUDIO_WRITE(value) sn76489_write(value)
#endif
#else
#define SORDM5_AUDIO_RESET() ((void)0)
#define SORDM5_AUDIO_WRITE(value) ((void)(value))
#endif
#ifndef SORDM5_AUDIO_MARK
#define SORDM5_AUDIO_MARK(cycles) ((void)0)
#endif

#define ROM_PAGE_SIZE 0x0800u

// VDP se alokuje až po výběru SORD M5: 16 kB VRAM by jinak drželo RAM
// i strojům, které videoprocesor nemají (Ondra, PMD 85).
static tms9918_t *vdp;
static z80ctc_t ctc;
// Monitor i cartridge jsou jen ukazatele: buď na vestavěný obraz ve flash,
// nebo do XIP přihrádky cart_flash, když přišly ze SD. V machine_ram tím
// nesedí ani bajt ROM, takže je celých 64 kB k dispozici jako RAM — to je
// podmínka pro budoucí přepínač RAM/ROM (u Ondry to dělá mp1_enabled).
// Výchozí je vestavěný obraz, takže mem_read() nikdy nedereferencuje NULL.
static const uint8_t *monitor = sord_monitor_rom;
static const uint8_t *cart;
static uint32_t cart_len;                       // 0 = bez cartridge
static uint32_t rom_end = SORDM5_CART_BASE;     // pod tím je ROM, ne RAM
static int ram_overlay;                         // 1 = RAM i pod ROM
static uint32_t irq_count;                      // diagnostika přerušení
static int frame_hz = SORDM5_FPS;               // PAL, přepíná menu

int sordm5_fps(void) { return frame_hz; }

void sordm5_fps_toggle(void) {
    frame_hz = (frame_hz == SORDM5_FPS) ? SORDM5_FPS_NTSC : SORDM5_FPS;
}

const char *sordm5_fps_name(void) {
    return frame_hz == SORDM5_FPS_NTSC ? "NTSC 60 Hz" : "PAL 50 Hz";
}

// --- sběrnice -------------------------------------------------------
// ROM se čte přes XIP z flash, RAM z machine_ram. Až přijde přepínač
// RAM/ROM, shodí jen ram_overlay a mapa se překlopí na samou RAM.
static uint8_t PICOM8_HOT_FUNC(mem_read)(uint16_t addr) {
    if (!ram_overlay && addr < rom_end) {
        if (addr < SORDM5_MONITOR_SIZE) return monitor[addr];
        uint32_t off = addr - SORDM5_CART_BASE;
        return off < cart_len ? cart[off] : 0xffu;
    }
    return machine_ram[addr];
}

static void PICOM8_HOT_FUNC(mem_write)(uint16_t addr, uint8_t value) {
    // ROM is a read overlay. Writes always reach the underlying 64 kB RAM
    // so its contents are ready when the machine switches the overlay off.
    machine_ram[addr] = value;
}

static uint8_t PICOM8_HOT_FUNC(io_read)(uint16_t port16) {
    uint8_t port = (uint8_t)port16;
    if (port <= 0x03u) return ctc_read(&ctc, port & 3);

    // joystick 37, zrcadlený na 3F (A3 se nedekóduje)
    if ((port & 0xf7u) == 0x37u) return sordm5_joystick();

    // klávesnice 30-36, zrcadlená na 38-3E
    uint8_t row_port = port & 0xf7u;
    if (row_port >= 0x30u && row_port <= 0x36u)
        return sordm5_keyboard_row(row_port - 0x30u);

    if (!vdp) return 0xff;
    switch (port) {
    case 0x10: return vdp_read_data(vdp);
    case 0x11: return vdp_read_status(vdp);
    case 0x50: return 0x00;         // HALT/RESET klávesa není zapojená
    default:   return 0xff;
    }
}

static void PICOM8_HOT_FUNC(io_write)(uint16_t port16, uint8_t value) {
    uint8_t port = (uint8_t)port16;
    if (port <= 0x03u) { ctc_write(&ctc, port & 3, value); return; }
    if (port >= 0x20u && port <= 0x2fu) { SORDM5_AUDIO_WRITE(value); return; }
    if (!vdp) return;
    switch (port) {
    case 0x10: vdp_write_data(vdp, value); break;
    case 0x11: vdp_write_control(vdp, value); break;
    default: break;
    }
}

static const cpu_bus_t sordm5_cpu_bus = {
    .mem_read = mem_read,
    .mem_write = mem_write,
    .io_read = io_read,
    .io_write = io_write,
};

// --- přerušení CTC --------------------------------------------------
static void PICOM8_HOT_FUNC(service_ctc_interrupt)(void) {
    ctc_pending_t pending = ctc_get_pending(&ctc);
    if (!pending.valid) return;
    // Jádro nevrací, jestli přerušení přijalo, proto se IFF1 testuje předem.
    if (!z80_get_iff1() || z80_pending_delayed_ei()) return;
    cpu_interrupt(0, pending.vector);
    ctc_acknowledge(&ctc, pending.channel);
    ++irq_count;
}

// --- monitor a cartridge --------------------------------------------
// Obojí se jen „zasune": uloží se ukazatel do flash. Konec namapované
// cartridge se zarovná na 2 kB stránku jako na skutečném stroji, nad ním
// začíná RAM.
void sordm5_mount_monitor(const uint8_t *rom) {
    monitor = rom ? rom : sord_monitor_rom;
}

void sordm5_mount_cart(const uint8_t *rom, uint32_t len) {
    if (!rom || !len) {
        cart = NULL;
        cart_len = 0;
        rom_end = SORDM5_CART_BASE;
        return;
    }
    if (len > SORDM5_CART_MAX) len = SORDM5_CART_MAX;
    cart = rom;
    cart_len = len;

    uint32_t mapped = ((len + ROM_PAGE_SIZE - 1u) / ROM_PAGE_SIZE) *
                      ROM_PAGE_SIZE;
    rom_end = SORDM5_CART_BASE + mapped;
}

void sordm5_mount_builtin_cart(void) {
    sordm5_mount_cart(sord_cart_basic, (uint32_t)sord_cart_basic_len);
}

// --- start a reset --------------------------------------------------
void sordm5_bus_reset(int clear_ram) {
    // machine_ram je celá RAM; ROM v ní neleží, takže se maže od nuly.
    if (clear_ram) memset(machine_ram, 0, MACHINE_RAM_SIZE);
    if (vdp) vdp_reset(vdp);
    ctc_reset(&ctc);
    SORDM5_AUDIO_RESET();
    sordm5_keyboard_reset();
    cpu_reset();
}

// Core 1, před bootem. 0 = na VDP nezbyla RAM.
int sordm5_alloc_vdp(void) {
    if (!vdp) vdp = (tms9918_t *)calloc(1, sizeof *vdp);
    return vdp != NULL;
}

void sordm5_release_vdp(void) {
    free(vdp);
    vdp = NULL;
}

void sordm5_bus_init(void) {
    // Monitor i cartridge vybral prepare() na Core 1; bez něj jede vestavěný.
    tms9918_video_bind(vdp);
    cpu_bind_bus(&sordm5_cpu_bus);
    sordm5_bus_reset(1);
}

tms9918_t *sordm5_vdp(void) { return vdp; }

// Pro uložené pozice (libretro): stav CTC je jinak schovaný tady.
z80ctc_t *sordm5_ctc(void) { return &ctc; }

uint32_t sordm5_take_irq_count(void) {
    uint32_t n = irq_count;
    irq_count = 0;
    return n;
}

// Za kolik taktů může kterýkoli běžící kanál CTC vypršet. Dokud tolik
// taktů neuplyne, nemá smysl do CTC vůbec sahat — a to je na M0+ znát,
// protože ctc_tick() je volání navíc na každou instrukci.
static int PICOM8_HOT_FUNC(ctc_cycles_to_event)(void) {
    int best = 1 << 24;
    for (int i = 0; i < 4; ++i) {
        const ctc_channel_t *ch = &ctc.ch[i];
        if (!ch->running || ch->counterMode || ch->periodCycles <= 0)
            continue;
        if (ch->remainingCycles < best) best = ch->remainingCycles;
    }
    return best > 0 ? best : 1;
}

// --- snímek ---------------------------------------------------------
int PICOM8_HOT_FUNC(sordm5_run_frame)(void) {
    const int target = (int)(((int)SORDM5_CPU_HZ + frame_hz / 2) / frame_hz);
    int cycles = 0;
    int pending_ticks = 0;
    int next_event = ctc_cycles_to_event();

    while (cycles < target) {
        // RETI (ED 4D) se hlídá jen během obsluhy přerušení, ať se
        // daisy-chain dozví o návratu z ISR.
        int reti = 0;
        if (ctc.underServiceCount > 0) {
            uint16_t pc = (uint16_t)z80_get_pc();
            reti = mem_read(pc) == 0xedu &&
                   mem_read((uint16_t)(pc + 1)) == 0x4du;
        }
        SORDM5_AUDIO_MARK(cycles);
        int taken = cpu_step();
        if (reti) ctc_return_from_interrupt(&ctc);
        cycles += taken;

        // Časovače se doženou najednou, až může něco vypršet.
        pending_ticks += taken;
        if (pending_ticks >= next_event) {
            ctc_tick(&ctc, pending_ticks);
            pending_ticks = 0;
            next_event = ctc_cycles_to_event();
        }
        if (ctc.pendingCount) service_ctc_interrupt();
    }

    if (pending_ticks) ctc_tick(&ctc, pending_ticks);

    // VBlank: VDP INT jde na kanál 3 CTC (MAME m5.cpp: CK3 = VDP INT).
    if (!vdp) { video_publish(); return cycles; }
    vdp_begin_vblank(vdp);
    if (vdp_interrupt_enabled(vdp)) {
        ctc_trigger(&ctc, 3);
        service_ctc_interrupt();
    }

    video_publish();
    return cycles;
}
