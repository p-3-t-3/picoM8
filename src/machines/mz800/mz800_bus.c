// mz800_bus.c — Sharp MZ-800 board: memory banking, GDG, 8255, 8253,
// Z80 PIO, interrupts and the frame loop. Port of mz800.js, gdg.js,
// i8255.js, i8253.js, z80-pio.js and video-timing.js from the webulator.
//
// Hot code lives in the Z80 overlay (PICOM8_Z80_FUNC), so it costs SRAM
// only while a Z80 machine runs.
#include "mz800.h"
#include "../../core/picom8_sections.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../cpu/z80/z80.h"

#include <stdlib.h>
#include <string.h>

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
#define MZ800_AUDIO 1
#else
#define MZ800_AUDIO 0
#endif

// FN: per-instruction or per-access path, kept in the Z80 SRAM overlay.
// COLD: I/O and timer bookkeeping, runs from flash and must not be inlined
// into the hot path (that would copy it into the overlay).
#define FN(name) PICOM8_Z80_FUNC(name)
#define COLD __attribute__((noinline))
// PER_LINE: runs every scanline (beam events, 8253, PIO sampling); in the overlay
// too, so the flash cache shared with Core 1 and the ROMs is not in the way.
#define PER_LINE(name) __attribute__((noinline)) FN(name)

// Host-only counters for profiling the board (tools/host/mz800_test).
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
mz800_stats_t mz800_stats;
#define STAT(field) (++mz800_stats.field)
#else
#define STAT(field) ((void)0)
#endif

// --- beam geometry (GDG ticks, row 0 = first top-border line) ----------
#define LINE            MZ800_LINE_TICKS
#define FRAME           MZ800_FRAME_TICKS
#define HBLN_START      790u
#define HBLN_END        150u
#define VBLN_START      (245u * LINE + 790u)
#define VBLN_END        (45u * LINE + 790u)
#define HS_START        928u
#define VS_START        (287u * LINE + 792u)
#define VS_END          792u
#define HSYNC_EDGE      950u
#define TEMPO_LINES     229u
#define CURSOR_FRAMES   25u

static uint8_t *vram;                   // 16 kB, heap
static int sw1_mz700;                   // rear switch, kept across resets

// =====================================================================
// GDG registers
// =====================================================================
static struct {
    uint8_t dmd, mode700, wf, rf;
    uint8_t palette[4];
    uint8_t palette_switch;
    uint16_t sof;
    uint8_t sw, ssa, sea, bcol, cksw;
} gdg;

static void gdg_reset(void) {
    memset(&gdg, 0, sizeof gdg);
    gdg.wf = gdg.rf = 0x01;
    for (int i = 0; i < 4; ++i) gdg.palette[i] = (uint8_t)i;
    gdg.sw = gdg.sea = 0x7d;
}

// =====================================================================
// Beam position
// =====================================================================
static uint32_t ticks;                  // GDG ticks into the current frame
static uint32_t frames;                 // frames since reset

static inline int beam_vblank(void) { return ticks >= VBLN_START || ticks < VBLN_END; }
static inline uint32_t beam_column(void) { return ticks % LINE; }
static inline int beam_hblank(void) {
    uint32_t c = beam_column();
    return c >= HBLN_START || c < HBLN_END;
}
static inline int beam_tempo(void) {
    uint32_t lines = frames * MZ800_FRAME_LINES + ticks / LINE;
    return (int)((lines / TEMPO_LINES) & 1u);
}
static inline int beam_cursor(void) { return (int)((frames / CURSOR_FRAMES) & 1u); }

// IN CEh: D7 /HBLN D6 /VBLN D5 /HS D4 /VS D2 CKSW D1 MOD (1 = MZ-800) D0 TEMPO.
static COLD uint8_t gdg_status(void) {
    uint32_t c = beam_column();
    int hblank = c >= HBLN_START || c < HBLN_END;
    int hsync = c >= HS_START;
    int vsync = ticks >= VS_START || ticks < VS_END;
    return (uint8_t)((hblank ? 0 : 0x80) | (beam_vblank() ? 0 : 0x40) |
                     (hsync ? 0 : 0x20) | (vsync ? 0 : 0x10) |
                     (gdg.cksw ? 0x04 : 0) | (sw1_mz700 ? 0 : 0x02) |
                     (beam_tempo() ? 0x01 : 0));
}

// =====================================================================
// 8253 PIT: CLK0 = CKMS 1.108 MHz, CLK1 = HSYNC, CLK2 = OUT1.
// =====================================================================
typedef struct {
    uint8_t rw, mode, write_low, read_low, latched, latch_low;
    uint8_t enabled, out, pending, gate, temporary_low;
    uint16_t reload, latch;
    uint32_t counter, half_remaining;
} pit_channel_t;

static pit_channel_t pit[3];
static int32_t ckms_sync_ticks;         // ticks already turned into CLK0 edges

static void pit_reset(void) {
    memset(pit, 0, sizeof pit);
    for (int i = 0; i < 3; ++i) {
        pit[i].rw = 3;
        pit[i].write_low = pit[i].read_low = pit[i].latch_low = 1;
        pit[i].gate = 1;
    }
}

static inline uint32_t pit_period(const pit_channel_t *c) {
    return c->reload ? c->reload : 65536u;
}

static void pit_edge(int ch);

static void PER_LINE(pit_edge)(int ch) {
    pit_channel_t *c = &pit[ch];
    if (!c->enabled || !c->gate) return;
    if (c->pending) {
        c->counter = pit_period(c);
        c->pending = 0;
        if (c->mode == 3) {
            c->out = 1;
            c->half_remaining = (c->counter + 1u) / 2u;
        }
        return;
    }
    switch (c->mode) {
    case 3: {
        uint32_t period = pit_period(c);
        if (c->half_remaining <= 1u) {
            c->out = !c->out;
            c->half_remaining = c->out ? (period + 1u) / 2u : period / 2u;
        } else {
            --c->half_remaining;
        }
        c->counter = (c->half_remaining * 2u) & 0xffffu;
        break;
    }
    case 0:
        if (c->counter > 0 && --c->counter == 0) c->out = 1;
        break;
    case 2:
        if (c->temporary_low) {
            c->temporary_low = 0;
            c->counter = pit_period(c);
            c->out = 1;
            if (ch == 1) pit_edge(2);   // OUT1 rising edge clocks counter 2
        } else if (c->counter > 1 && --c->counter == 1) {
            c->out = 0;
            c->temporary_low = 1;
        }
        break;
    default:
        break;                          // other modes are not used on the MZ-800
    }
}

// CLK0 runs at GDG/16; bring counter 0 up to the current beam position.
static void PER_LINE(pit0_sync)(void) {
    STAT(pit0_sync);
    int32_t delta = (int32_t)ticks - ckms_sync_ticks;
    if (delta < 16) return;
    uint32_t edges = (uint32_t)delta >> 4;
    ckms_sync_ticks += (int32_t)(edges << 4);
    pit_channel_t *c = &pit[0];
    if (!c->enabled || !c->gate) return;
    if (c->mode != 3) {
        while (edges--) pit_edge(0);
        return;
    }
    uint32_t period = pit_period(c);
    if (c->pending) {
        c->counter = period;
        c->pending = 0;
        c->out = 1;
        c->half_remaining = (period + 1u) / 2u;
        --edges;
    }
    while (edges) {
        uint32_t n = edges < c->half_remaining ? edges : c->half_remaining;
        c->half_remaining -= n;
        edges -= n;
        if (!c->half_remaining) {
            c->out = !c->out;
            c->half_remaining = c->out ? (period + 1u) / 2u : period / 2u;
        }
    }
    c->counter = (c->half_remaining * 2u) & 0xffffu;
}

static COLD void pit_set_gate(int ch, int level) {
    pit_channel_t *c = &pit[ch];
    level = level != 0;
    if (c->gate == level) return;
    if (ch == 0) pit0_sync();
    c->gate = (uint8_t)level;
    if (c->mode == 2 || c->mode == 3) {
        c->out = 1;
        c->temporary_low = 0;
        c->pending = 1;
        c->half_remaining = 0;
    }
}

static COLD void pit_write(int port, uint8_t v) {
    port &= 3;
    if (port == 3) {
        int select = (v >> 6) & 3;
        if (select == 3) return;
        pit_channel_t *c = &pit[select];
        if (select == 0) pit0_sync();
        int rw = (v >> 4) & 3;
        if (rw == 0) {
            if (!c->latched) {
                c->latch = (uint16_t)(c->counter & 0xffffu);
                c->latched = 1;
                c->latch_low = 1;
            }
            return;
        }
        c->rw = (uint8_t)rw;
        c->mode = (uint8_t)((v >> 1) & 7);
        if (c->mode >= 6) c->mode -= 4;
        c->write_low = c->read_low = 1;
        c->latched = 0;
        c->enabled = 0;
        c->pending = 0;
        c->out = c->mode != 0;
        c->temporary_low = 0;
        c->half_remaining = 0;
        return;
    }
    pit_channel_t *c = &pit[port];
    if (port == 0) pit0_sync();
    if (c->rw == 1) {
        c->reload = (uint16_t)((c->reload & 0xff00u) | v);
    } else if (c->rw == 2) {
        c->reload = (uint16_t)((c->reload & 0x00ffu) | (v << 8));
    } else if (c->write_low) {
        c->reload = (uint16_t)((c->reload & 0xff00u) | v);
        c->write_low = 0;
        return;
    } else {
        c->reload = (uint16_t)((c->reload & 0x00ffu) | (v << 8));
        c->write_low = 1;
    }
    c->pending = 1;
    c->enabled = 1;
    c->out = c->mode != 0;
}

static COLD uint8_t pit_read(int port) {
    port &= 3;
    if (port == 3) return 0xff;
    pit_channel_t *c = &pit[port];
    if (port == 0) pit0_sync();
    uint16_t v = c->latched ? c->latch : (uint16_t)(c->counter & 0xffffu);
    uint8_t out;
    if (c->rw == 1) {
        out = (uint8_t)v;
    } else if (c->rw == 2) {
        out = (uint8_t)(v >> 8);
    } else {
        int low = c->latched ? c->latch_low : c->read_low;
        out = low ? (uint8_t)v : (uint8_t)(v >> 8);
        if (c->latched) {
            c->latch_low = !c->latch_low;
            if (c->latch_low) c->latched = 0;
        } else {
            c->read_low = !c->read_low;
        }
    }
    if (c->latched && c->rw != 3) c->latched = 0;
    return out;
}

// =====================================================================
// 8255 PPI: PA keyboard column, PB keyboard rows, PC tape/sound/INT mask.
// =====================================================================
static uint8_t ppi_control, ppi_out[3];
static uint8_t e008_control;

static inline int ppi_is_input(int port, int bit) {
    if (port == 0) return (ppi_control & 0x10) != 0;
    if (port == 1) return (ppi_control & 0x02) != 0;
    return (ppi_control & (bit >= 4 ? 0x08 : 0x01)) != 0;
}

// PC7 /VBLN, PC6 556 cursor timer, PC5 tape data, PC4 motor; low nibble 1.
static uint8_t port_c_inputs(void) {
    return (uint8_t)(0x0f | (beam_vblank() ? 0 : 0x80) |
                     (beam_cursor() ? 0x40 : 0) | mz800_tape_port_c_inputs());
}

static COLD uint8_t ppi_read(int port) {
    port &= 3;
    if (port == 3) return 0xff;
    if (port == 0) return ppi_is_input(0, 0) ? 0xff : ppi_out[0];
    if (port == 1)
        return ppi_is_input(1, 0) ? mz800_keyboard_column(ppi_out[0] & 0x0fu)
                                  : ppi_out[1];
    uint8_t in = port_c_inputs();
    uint8_t lo_mask = ppi_is_input(2, 0) ? 0x0f : 0x00;
    uint8_t hi_mask = ppi_is_input(2, 4) ? 0xf0 : 0x00;
    uint8_t mask = lo_mask | hi_mask;
    return (uint8_t)((in & mask) | (ppi_out[2] & ~mask));
}

// =====================================================================
// Z80 PIO (channel A: PA4 = 8253 OUT0, PA5 = /VBLN)
// =====================================================================
typedef struct {
    uint8_t mode, direction, output, vector, interrupt_enabled;
    uint8_t control, mask, expect, active, pending, in_service, inputs;
} pio_channel_t;

enum { PIO_EXPECT_NONE = 0, PIO_EXPECT_DIRECTION, PIO_EXPECT_MASK };

static pio_channel_t pio[2];

static void pio_reset(void) {
    memset(pio, 0, sizeof pio);
    for (int i = 0; i < 2; ++i) {
        pio[i].mode = 1;
        pio[i].direction = 0xff;
        pio[i].control = 0x07;
        pio[i].mask = 0xff;
        pio[i].inputs = 0xff;
    }
}

static void pio_write_control(pio_channel_t *c, uint8_t v) {
    if (c->expect == PIO_EXPECT_DIRECTION) {
        c->direction = v; c->expect = PIO_EXPECT_NONE; c->active = 0; return;
    }
    if (c->expect == PIO_EXPECT_MASK) {
        c->mask = v; c->expect = PIO_EXPECT_NONE; c->active = 0; return;
    }
    if (!(v & 1)) { c->vector = v & 0xfe; return; }
    switch (v & 15) {
    case 0x0f:
        c->mode = (v >> 6) & 3;
        c->expect = c->mode == 3 ? PIO_EXPECT_DIRECTION : PIO_EXPECT_NONE;
        c->pending = 0;
        c->active = 0;
        break;
    case 0x07:
        c->control = v;
        c->interrupt_enabled = (v & 0x80) != 0;
        c->expect = (v & 0x10) ? PIO_EXPECT_MASK : PIO_EXPECT_NONE;
        if (v & 0x10) { c->pending = 0; c->active = 0; }
        break;
    case 0x03:
        c->interrupt_enabled = (v & 0x80) != 0;
        break;
    default:
        break;
    }
}

static void PER_LINE(pio_sample)(pio_channel_t *c, uint8_t inputs) {
    c->inputs = inputs;
    if (c->mode != 3) { c->active = 0; return; }
    uint8_t selected = (uint8_t)(~c->mask & c->direction);
    uint8_t bits = (uint8_t)(((c->control & 0x20) ? inputs : (uint8_t)~inputs) & selected);
    int condition = selected && ((c->control & 0x40) ? bits == selected : bits != 0);
    // The edge latches the request even while interrupts are disabled; it is
    // raised once they are enabled (as MAME's z80pio models it). BASIC 1Z-016
    // and MZ-2Z316 set the mask while 8253 OUT0 is already low, enable
    // interrupts afterwards and wait for that first interrupt.
    if (condition && !c->active && !c->in_service)
        c->pending = 1;
    c->active = (uint8_t)condition;
}

static uint8_t PER_LINE(pio_port_a_pins)(void) {
    pit0_sync();
    return (uint8_t)(0xcf | (pit[0].out ? 0x10 : 0) | (beam_vblank() ? 0 : 0x20));
}

static inline int pio_pending(void) {
    for (int i = 0; i < 2; ++i)
        if (pio[i].pending && pio[i].interrupt_enabled && !pio[i].in_service)
            return 1;
    return 0;
}

static inline int pio_in_service(void) { return pio[0].in_service | pio[1].in_service; }

static COLD int pio_acknowledge(void) {
    for (int i = 0; i < 2; ++i) {
        pio_channel_t *c = &pio[i];
        if (c->pending && c->interrupt_enabled && !c->in_service) {
            c->pending = 0;
            c->in_service = 1;
            return c->vector;
        }
    }
    return -1;
}

static COLD void pio_reti(void) {
    for (int i = 0; i < 2; ++i)
        if (pio[i].in_service) { pio[i].in_service = 0; return; }
}

static COLD uint8_t pio_read(int port) {
    port &= 3;
    if (port < 2) return 0xff;
    pio_channel_t *c = &pio[port & 1];
    if (c == &pio[0]) c->inputs = pio_port_a_pins();
    return (uint8_t)((c->inputs & c->direction) | (c->output & ~c->direction));
}

static COLD void pio_write(int port, uint8_t v) {
    port &= 3;
    pio_channel_t *c = &pio[port & 1];
    if (port < 2) pio_write_control(c, v);
    else c->output = v;
}

// =====================================================================
// Interrupts and sound gates
// =====================================================================
// CPU /INT = PIO request OR (8255 PC2 unmasks AND 8253 OUT2), level.
static uint8_t irq_request;
static uint8_t beep_active;
static uint32_t beep_hz;
static uint32_t beep_mark;              // ticks up to which the beeper is clocked

// The beeper is a plain square wave of known pitch, so it is not clocked per
// instruction: it catches up every few scanlines, before each pitch or gate
// change and at the end of the frame. Changes still land on the exact
// instruction boundary.
static inline void beeper_sync(void) {
#if MZ800_AUDIO
    if (beep_active) sn76489_beeper_advance(1, (ticks - beep_mark) / 5u);
#endif
    beep_mark = ticks;
}

static void PER_LINE(update_irq)(void) {
    int pc2 = !ppi_is_input(2, 2) && (ppi_out[2] & 0x04);
    irq_request = (uint8_t)((pc2 && pit[2].out) || pio_pending());
}

// 8253 OUT0 is the built-in beeper; PC0 = 0 mutes it (when an output).
static COLD void update_beeper(void) {
    const pit_channel_t *c = &pit[0];
    int on = c->enabled && c->gate && c->mode == 3 &&
             (ppi_is_input(2, 0) || (ppi_out[2] & 0x01));
    uint32_t hz = on ? MZ800_CKMS_HZ / pit_period(c) : 0;
    if (hz > 15000u) on = 0;            // above the PWM sample rate's band
    beeper_sync();                      // cycles so far keep the old pitch
#if MZ800_AUDIO
    if (on && hz != beep_hz) sn76489_beeper_set_tone(hz);
    // A silent beeper is not clocked at all; leave a zero sample behind so
    // the mixer holds silence, not the last level.
    if (!on && beep_active) sn76489_beeper_advance(0, 256);
#endif
    if (on) beep_hz = hz;
    beep_active = (uint8_t)on;
}

static COLD void ppi_write(int port, uint8_t v) {
    port &= 3;
    if (port == 3) {
        if (v & 0x80) {
            ppi_control = v;
            memset(ppi_out, 0, sizeof ppi_out);
        } else {
            int bit = (v >> 1) & 7;
            if (v & 1) ppi_out[2] |= (uint8_t)(1u << bit);
            else ppi_out[2] &= (uint8_t)~(1u << bit);
        }
    } else if (!ppi_is_input(port, 0) || port == 2) {
        if (port < 2) {
            ppi_out[port] = v;
        } else {
            for (int bit = 0; bit < 8; ++bit)
                if (!ppi_is_input(2, bit))
                    ppi_out[2] = (uint8_t)((ppi_out[2] & ~(1u << bit)) | (v & (1u << bit)));
        }
    }
    // Port A (keyboard column) is written hundreds of times per frame; only
    // port C and the control word reach the tape, beeper mute and INT mask.
    if (port < 2) return;
    if (!ppi_is_input(2, 1)) mz800_tape_port_c(ppi_out[2]);
    update_beeper();
    update_irq();
}

// =====================================================================
// Memory banking
// =====================================================================
static struct {
    uint8_t low_ram;            // 0000-0FFF: 0 = ROM
    uint8_t chars_ram;          // 1000-1FFF: 0 = CGROM (MZ-800) / CGROM
    uint8_t graphics_ram;       // 8000-BFFF (800) / C000 CGRAM (700): 0 = VRAM
    uint8_t upper_ram;          // E000-FFFF: 0 = ROM
    uint8_t inhibit_upper;      // OUT E5
    uint8_t saved_upper;
} bank;

// 4 kB pages. NULL = decode in the slow path (VRAM planes, I/O, ROM writes).
static const uint8_t *read_page[16];
static uint8_t *write_page[16];
// MZ-700 mode keeps page E (IPL ROM) fast and sends only its first 16 bytes,
// E000-E00F (8255, 8253, E008), to the slow path. 0x0001 never matches.
#define NO_IO_WINDOW 0x0001u
static uint16_t io_window = NO_IO_WINDOW;

static void restore_power_on_map(void) {
    bank.low_ram = 0;
    bank.upper_ram = 0;
    bank.chars_ram = gdg.mode700;
    bank.graphics_ram = gdg.mode700;
    bank.inhibit_upper = 0;
    bank.saved_upper = 0;
}

static void map_ram(int page) {
    read_page[page] = machine_ram + page * 0x1000u;
    write_page[page] = machine_ram + page * 0x1000u;
}

static void map_rom(int page, const uint8_t *rom) {
    read_page[page] = rom;
    write_page[page] = NULL;            // writes to ROM are dropped
}

static void map_slow(int page) {
    read_page[page] = NULL;
    write_page[page] = NULL;
}

static void update_fast_armed(void);

static COLD void rebuild_map(void) {
    STAT(rebuild_map);
    update_fast_armed();                // the trap needs the ROM at 0000h
    io_window = NO_IO_WINDOW;
    for (int p = 0; p < 16; ++p) map_ram(p);
    if (!bank.low_ram) map_rom(0, mz800_rom_monitor);
    if (!vram) {                        // before allocation: plain RAM only
        return;
    }
    if (gdg.mode700) {
        if (!bank.chars_ram) map_rom(1, mz800_rom_cg);
        if (!bank.graphics_ram) {
            read_page[0xc] = vram + 0x2000u;            // CGRAM
            write_page[0xc] = vram + 0x2000u;
        }
        if (!bank.upper_ram) {
            read_page[0xd] = vram + 0x3000u;            // text + colour VRAM
            write_page[0xd] = vram + 0x3000u;
            if (bank.inhibit_upper) {
                map_slow(0xe);                          // I/O, rest reads FF
            } else {
                map_rom(0xe, mz800_rom_ipl);            // ROM, writes -> slow
                io_window = 0xe000u;                    // E000-E00F I/O
            }
            if (bank.inhibit_upper) map_slow(0xf);
            else map_rom(0xf, mz800_rom_ipl + 0x1000u);
        }
        return;
    }
    if (!bank.chars_ram) map_rom(1, mz800_rom_cg);
    if (!bank.graphics_ram) {
        map_slow(0x8); map_slow(0x9);
        if (gdg.dmd & 0x04) { map_slow(0xa); map_slow(0xb); }
    }
    if (bank.inhibit_upper) {
        map_slow(0xe); map_slow(0xf);
    } else if (!bank.upper_ram) {
        map_rom(0xe, mz800_rom_ipl);
        map_rom(0xf, mz800_rom_ipl + 0x1000u);
    }
}

// --- bitmap VRAM planes ---------------------------------------------
// 320x200: planes I/II = 2 x 8 kB; 640x200: one 16 kB plane.
static inline int plane_offset(int plane, uint16_t addr) {
    uint32_t off = (uint32_t)(addr - 0x8000u) & 0x3fffu;
    if (gdg.dmd & 0x04) return plane == 0 ? (int)off : -1;
    if (off >= 0x2000u) return -1;
    if (plane == 0) return (int)off;
    if (plane == 1) return (int)(0x2000u + off);
    return -1;
}

static uint8_t FN(vram_read)(uint16_t addr) {
    uint8_t rf = gdg.rf, selected = rf & 15u, result = 0xff;
    if (!(rf & 0x80)) {
        for (int plane = 0; plane < 4; ++plane)
            if (selected & (1u << plane)) {
                int off = plane_offset(plane, addr);
                if (off >= 0) result &= vram[off];
            }
        return result;
    }
    // Search mode: 1 where the pixel colour matches the RF code.
    int count = (gdg.dmd & 0x04) ? 1 : 2;
    for (int plane = 0; plane < count; ++plane) {
        uint8_t value = vram[plane_offset(plane, addr)];
        result &= (selected & (1u << plane)) ? value : (uint8_t)~value;
    }
    return result;
}

static void FN(vram_write)(uint16_t addr, uint8_t value) {
    uint8_t wf = gdg.wf, selected = wf & 15u, mode = (wf >> 5) & 7u;
    int count = (gdg.dmd & 0x04) ? 1 : 2;
    for (int plane = 0; plane < count; ++plane) {
        int off = plane_offset(plane, addr);
        if (off < 0) continue;
        uint8_t old = vram[off];
        int on = (selected >> plane) & 1;
        switch (mode) {
        case 0: if (on) vram[off] = value; break;                   // SINGLE
        case 1: if (on) vram[off] = old ^ value; break;             // EXOR
        case 2: if (on) vram[off] = old | value; break;             // OR
        case 3: if (on) vram[off] = old & (uint8_t)~value; break;   // RESET
        case 4: case 5: vram[off] = on ? value : 0; break;          // REPLACE
        default: vram[off] = on ? (old | value) : (old & (uint8_t)~value); break; // PSET
        }
    }
}

// --- MZ-700 memory-mapped peripherals E000-E008 -----------------------
static COLD uint8_t peripheral_read(uint16_t a) {
    if (a <= 0xe003u) return ppi_read(a);
    if (a <= 0xe007u) return pit_read(a);
    if (a == 0xe008u)
        return (uint8_t)((beam_hblank() ? 0 : 0x80) | (gdg.cksw ? 0x04 : 0) |
                         (beam_tempo() ? 0x01 : 0));
    return 0xff;
}

static COLD void peripheral_write(uint16_t a, uint8_t v) {
    if (a <= 0xe003u) { ppi_write(a, v); return; }
    if (a <= 0xe007u) {
        pit_write(a, v);
        update_beeper();
        update_irq();
        return;
    }
    if (a == 0xe008u) {
        e008_control = v;
        pit_set_gate(0, v & 1);
        update_beeper();
    }
}

// Set by every I/O and slow-page access: only these (and beam events) can
// raise an interrupt, start the tape motor or change the banks, so the lean
// loop in mz800_run_frame() runs until one happens.
static uint8_t bus_touched;

static __attribute__((noinline)) uint8_t FN(mem_read_slow)(uint16_t a) {
    bus_touched = 1;
    STAT(slow_read);
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
    ++mz800_stats.slow_page[a >> 12];
    mz800_stats.slow_mode700 += gdg.mode700;
#endif
    if (!vram) return 0xff;
    if (gdg.mode700) {
        if (a >= 0xe000u && a < 0xe010u) {
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
            ++mz800_stats.periph_read[a & 15];
#endif
            return peripheral_read(a);
        }
        if (a >= 0xe010u && a < 0xf000u && !bank.inhibit_upper)
            return mz800_rom_ipl[a - 0xe000u];
        return 0xff;                    // inhibited ROM
    }
    if (a >= 0x8000u && a < 0xc000u) return vram_read(a);
    return 0xff;                        // inhibited upper bank
}

static __attribute__((noinline)) void FN(mem_write_slow)(uint16_t a, uint8_t v) {
    bus_touched = 1;
    STAT(slow_write);
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
    ++mz800_stats.slow_wpage[a >> 12];
    if (gdg.mode700 && a >= 0xe000u && a < 0xe010u) ++mz800_stats.periph_write[a & 15];
#endif
    if (!vram) return;
    if (gdg.mode700) {
        if (a >= 0xe000u && a < 0xe010u) peripheral_write(a, v);
        return;
    }
    if (a >= 0x8000u && a < 0xc000u) vram_write(a, v);
}

static uint8_t FN(mem_read)(uint16_t addr) {
    const uint8_t *page = read_page[addr >> 12];
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
    if (page && write_page[addr >> 12] == NULL) STAT(rom_reads);
#endif
    if (page && (addr & 0xfff0u) != io_window) return page[addr & 0x0fffu];
    return mem_read_slow(addr);
}

static void FN(mem_write)(uint16_t addr, uint8_t value) {
    uint8_t *page = write_page[addr >> 12];
    if (page) { page[addr & 0x0fffu] = value; return; }
    mem_write_slow(addr, value);
}

// =====================================================================
// I/O ports
// =====================================================================
static COLD uint8_t io_read(uint16_t port16) {
    bus_touched = 1;
    STAT(io_read);
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
    for (int i = 0; i < 16; ++i) {
        if (mz800_stats.io_port[i] && mz800_stats.io_port_id[i] != (uint8_t)port16) continue;
        mz800_stats.io_port_id[i] = (uint8_t)port16;
        ++mz800_stats.io_port[i];
        break;
    }
#endif
    uint8_t p = (uint8_t)port16;
    if (p == 0xce) return gdg_status();
    if (p >= 0xfc) return pio_read(p - 0xfc);
    if (!gdg.mode700 && p >= 0xd0 && p <= 0xd3) return ppi_read(p);
    if (!gdg.mode700 && p >= 0xd4 && p <= 0xd6) return pit_read(p - 0xd4);
    // Reading E0/E1 flips the CG/VRAM banks (the access direction counts).
    if (p == 0xe0) { bank.chars_ram = 0; bank.graphics_ram = 0; rebuild_map(); }
    else if (p == 0xe1) { bank.chars_ram = 1; bank.graphics_ram = 1; rebuild_map(); }
    return 0xff;
}

static COLD int gdg_write(uint16_t port16, uint8_t v) {
    uint8_t p = (uint8_t)port16;
    if (p == 0xcf) {
        switch ((port16 >> 8) & 0xffu) {
        case 1: gdg.sof = (uint16_t)((gdg.sof & 0x300u) | v); break;
        case 2: gdg.sof = (uint16_t)((gdg.sof & 0x0ffu) | ((v & 3u) << 8)); break;
        case 3: gdg.sw = v & 0x7f; break;
        case 4: gdg.ssa = v & 0x7f; break;
        case 5: gdg.sea = v & 0x7f; break;
        case 6: gdg.bcol = v & 15; break;
        case 7: gdg.cksw = (v >> 7) & 1; break;
        default: return 0;
        }
        return 1;
    }
    switch (p) {
    case 0xcc: gdg.wf = v; return 1;
    case 0xcd: gdg.rf = v; return 1;
    case 0xf0: {
        int index = (v >> 4) & 7;
        if (index == 4) gdg.palette_switch = v & 3;
        else if (index < 4) gdg.palette[index] = v & 15;
        return 1;
    }
    case 0xce:
        // DMD switches the display, not the bank flip-flops.
        gdg.dmd = v;
        gdg.mode700 = (v & 0x08) != 0;
        pit_set_gate(0, !gdg.mode700 || (e008_control & 1));
        update_beeper();
        rebuild_map();
        return 1;
    default:
        return 0;
    }
}

static COLD void io_write(uint16_t port16, uint8_t v) {
    bus_touched = 1;
    STAT(io_write);
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
    ++mz800_stats.out_port[port16 & 0xffu];
#endif
    uint8_t p = (uint8_t)port16;
    if (p >= 0xfc) { pio_write(p - 0xfc, v); update_irq(); return; }
    if (!gdg.mode700 && p >= 0xd0 && p <= 0xd3) { ppi_write(p, v); return; }
#if MZ800_AUDIO
    if (p == 0xf2) { sn76489_write(v); return; }
#else
    if (p == 0xf2) return;
#endif
    if (!gdg.mode700 && p >= 0xd4 && p <= 0xd7) {
        pit_write(p - 0xd4, v);
        update_beeper();
        update_irq();
        return;
    }
    if (gdg_write(port16, v)) return;
    switch (p) {
    case 0xe0: bank.low_ram = 1; bank.chars_ram = 1; break;
    case 0xe1: bank.upper_ram = 1; break;
    case 0xe2: bank.low_ram = 0; break;
    case 0xe3: bank.upper_ram = 0; break;
    case 0xe4: restore_power_on_map(); break;
    case 0xe5:
        if (!bank.inhibit_upper) bank.saved_upper = bank.upper_ram;
        bank.inhibit_upper = 1;
        break;
    case 0xe6:
        if (bank.inhibit_upper) bank.upper_ram = bank.saved_upper;
        bank.inhibit_upper = 0;
        break;
    default:
        return;
    }
    rebuild_map();
}

// =====================================================================
// Instant tape load: trap the monitor's tape read after the motor runs
// ---------------------------------------------------------------------
// RDINF (04D8h, header) and RDDAT (04F8h, data) of ROM 9Z-504M share the
// code from 04E6h: CALL MOTOR, CALL TMARK, then RTAPE reads BC bytes to
// HL; E = CCh for the header, 53h for data. The trap takes the block at:
//   04E6h  CALL MOTOR, when the tape is already in (PLAY pressed);
//   06ABh  MOTOR's spin-up delay, when MOTOR was called from 04E6h (the
//          tape went in at the PLAY prompt); its pushes are undone first;
//   04ECh  after MOTOR, as a fallback.
// It writes the block through the normal bus, exactly where RTAPE would,
// moves the tape past it and continues at 0554h, the ROM's own success
// exit (XOR A, restore registers, MSTOP, EI if enabled, RET). Software
// with its own loader still reads the waveform. Only with the ROM mapped
// at 0000h.
#define TAPE_MOTOR  0x04e6u     // CALL MOTOR
#define TAPE_TRAP   0x04ecu     // after MOTOR succeeded
#define MOTOR_SPIN  0x06abu     // MOTOR: motor on, spin-up delay
#define MOTOR_RET   0x04e9u     // return address of CALL MOTOR at 04E6h
#define TAPE_OK     0x0554u     // success exit
#define TAPE_HEADER 0xccu       // E for the header block
#define TAPE_DATA   0x53u       // E for the data block

static uint8_t tape_mode = MZ800_TAPE_INSTANT;
static uint8_t fast_armed;

void mz800_set_tape_mode(int mode) {
    tape_mode = (uint8_t)(mode < MZ800_TAPE_REAL ? MZ800_TAPE_REAL :
                          mode > MZ800_TAPE_INSTANT ? MZ800_TAPE_INSTANT : mode);
}
int mz800_tape_mode(void) { return tape_mode; }

static void update_fast_armed(void) {
    fast_armed = (uint8_t)(tape_mode == MZ800_TAPE_INSTANT && !bank.low_ram &&
                           mz800_tape_fast_block() != 0);
}

static uint16_t read_word(uint16_t addr) {
    return (uint16_t)(mem_read(addr) | (mem_read((uint16_t)(addr + 1)) << 8));
}

static COLD int fast_tape_trap(uint16_t pc) {
    z80_state_t st;
    z80_get_state(&st);
    if (pc == MOTOR_SPIN) {
        // MOTOR pushed BC, DE, HL below the return address.
        uint16_t sp = (uint16_t)st.sp;
        if (read_word((uint16_t)(sp + 6)) != MOTOR_RET) return 0;
        uint16_t hl = read_word(sp), de = read_word((uint16_t)(sp + 2));
        uint16_t bc = read_word((uint16_t)(sp + 4));
        st.h = hl >> 8; st.l = hl & 0xff;
        st.d = de >> 8; st.e = de & 0xff;
        st.b = bc >> 8; st.c = bc & 0xff;
        st.sp = (sp + 8) & 0xffff;
    }
    int block = mz800_tape_fast_block();
    uint16_t addr = (uint16_t)((st.h << 8) | st.l);
    uint32_t size = (uint32_t)((st.b << 8) | st.c);
    if (st.e == TAPE_HEADER && block == 1) {
        const uint8_t *h = mz800_tape_header();
        if (size > 128u) size = 128u;
        for (uint32_t i = 0; i < size; ++i) mem_write((uint16_t)(addr + i), h[i]);
        mz800_tape_skip_header();
    } else if (st.e == TAPE_DATA && block == 2) {
        uint32_t have = mz800_tape_data_size();
        if (size > have) size = have;
        uint8_t chunk[128];
        for (uint32_t off = 0; off < size; off += sizeof chunk) {
            uint32_t n = size - off < sizeof chunk ? size - off : (uint32_t)sizeof chunk;
            if (!mz800_tape_read(off, chunk, n)) return 0;   // the ROM reads it instead
            for (uint32_t j = 0; j < n; ++j)
                mem_write((uint16_t)(addr + off + j), chunk[j]);
        }
        mz800_tape_skip_data();
    } else {
        return 0;
    }
    st.pc = TAPE_OK;
    z80_set_state(&st);
    return 1;
}

static const cpu_bus_t mz800_cpu_bus = {
    .mem_read = mem_read,
    .mem_write = mem_write,
    .io_read = io_read,
    .io_write = io_write,
};

// =====================================================================
// Beam events: one per line, at HSYNC (column 950).
// =====================================================================
static uint32_t next_event;             // ticks of the next event
static uint32_t event_line;

// One event per line, at HSYNC: it clocks 8253 counter 1 and samples the
// PIO inputs (PA4 OUT0, PA5 /VBLN), so a /VBLN edge reaches the PIO 32 T
// after column 790. Status reads still see the exact beam position.
static void PER_LINE(run_events)(void) {
    STAT(events);
    while (ticks >= next_event) {
        if (pio[0].mode == 3) pio_sample(&pio[0], pio_port_a_pins());
        pit_edge(1);                    // HSYNC clocks counter 1 (-> counter 2)
        if ((event_line & 7u) == 7u) beeper_sync();
        ++event_line;
        next_event = event_line * LINE + HSYNC_EDGE;
    }
    update_irq();
}

static COLD void service_interrupt(void) {
    STAT(irq_checks);
    if (!z80_get_iff1() || z80_pending_delayed_ei()) return;
    int vector = pio_acknowledge();
    cpu_interrupt(0, vector < 0 ? 0xff : vector);
    update_irq();
}

int FN(mz800_run_frame)(void) {
    int cycles = 0;
    update_fast_armed();
    while (ticks < FRAME) {
        if (!(fast_armed | irq_request | pio_in_service() | mz800_tape_running)) {
            // Nothing to watch per instruction: run to the next beam event,
            // or until the program touches I/O or a slow page.
            uint32_t limit = next_event < FRAME ? next_event : FRAME;
            bus_touched = 0;
            do {
                int taken = cpu_step();
                STAT(instructions);
                cycles += taken;
                ticks += (uint32_t)taken * 5u;
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
                if (beep_active) mz800_stats.beep_ref_t += (uint32_t)taken;
#endif
            } while (ticks < limit && !bus_touched);
            if (ticks >= next_event) run_events();
            if (irq_request) service_interrupt();
            continue;
        }
        if (fast_armed) {
            uint16_t pc = (uint16_t)z80_get_pc();
            if ((pc == TAPE_MOTOR || pc == TAPE_TRAP || pc == MOTOR_SPIN) && fast_tape_trap(pc))
                update_fast_armed();
        }
        int reti = 0;
        if (pio_in_service()) {
            STAT(reti_checks);
            uint16_t pc = (uint16_t)z80_get_pc();
            reti = mem_read(pc) == 0xedu && mem_read((uint16_t)(pc + 1)) == 0x4du;
        }
        int taken = cpu_step();
        STAT(instructions);
        if (reti) { pio_reti(); update_irq(); }
        cycles += taken;
        ticks += (uint32_t)taken * 5u;
#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
        if (beep_active) mz800_stats.beep_ref_t += (uint32_t)taken;
#endif
        if (mz800_tape_running) mz800_tape_advance((uint32_t)taken);
        if (ticks >= next_event) run_events();
        if (irq_request) service_interrupt();
    }
    beeper_sync();
    ticks -= FRAME;
    beep_mark -= FRAME;
    next_event -= FRAME;
    event_line -= MZ800_FRAME_LINES;
    ckms_sync_ticks -= (int32_t)FRAME;
    ++frames;
    video_publish();
    return cycles;
}

// =====================================================================
// Reset, allocation, renderer access
// =====================================================================
void mz800_set_sw1_mz700(int mz700) { sw1_mz700 = mz700 != 0; }
int  mz800_sw1_mz700(void) { return sw1_mz700; }

void mz800_bus_reset(int clear_ram) {
    if (clear_ram) {
        memset(machine_ram, 0, MACHINE_RAM_SIZE);
        if (vram) memset(vram, 0, MZ800_VRAM_SIZE);
    }
    gdg_reset();
    pit_reset();
    pio_reset();
    ppi_control = 0x9b;
    memset(ppi_out, 0, sizeof ppi_out);
    e008_control = 0;
    ticks = 0;
    beep_mark = 0;
    frames = 0;
    ckms_sync_ticks = 0;
    event_line = 0;
    next_event = HSYNC_EDGE;
    restore_power_on_map();
    rebuild_map();
    pit_set_gate(0, 1);                 // CKMS gate open in MZ-800 mode
    beep_hz = 0;
#if MZ800_AUDIO
    sn76489_reset();
    sn76489_set_clock(MZ800_PSG_HZ);
    sn76489_beeper_reset(MZ800_CPU_HZ, 1000u);
#endif
    update_beeper();
    update_irq();
    mz800_keyboard_reset();
    mz800_tape_reset();
    cpu_reset();
}

int mz800_alloc_vram(void) {
    if (!vram) vram = (uint8_t *)calloc(1, MZ800_VRAM_SIZE);
    return vram != NULL;
}

void mz800_release_vram(void) {
    free(vram);
    vram = NULL;
}

void mz800_bus_init(void) {
    cpu_bind_bus(&mz800_cpu_bus);
    mz800_bus_reset(1);
}

// Both are also read by the wide scanout interrupt: SRAM overlay.
const uint8_t *FN(mz800_vram)(void) { return vram; }

void FN(mz800_gdg_view)(mz800_gdg_view_t *view) {
    view->dmd = gdg.dmd;
    view->border = gdg.bcol;
    for (int i = 0; i < 4; ++i) view->palette[i] = gdg.palette[i];
    view->sof = gdg.sof;
    view->sw = gdg.sw;
    view->ssa = gdg.ssa;
    view->sea = gdg.sea;
}
