// Mato (Statny majetok Zavadka, 1989), after the Mato webulator.
//
// A PMD 85-1 relative on the same board model (pmd85_bus.c, variant
// PMD85_VARIANT_MATO): 8080 at 2.048 MHz, RAM 0000-7FFF, 16 KB ROM at
// 8000-BFFF (mirrored from 0000h after reset until the CPU first runs above
// 7FFFh), video RAM C000-FFFF shown as 288x256 from bits 0-5. One 8255 at
// F4-F7 serves the keyboard, the PC1 buzzer and the tape (PC0 out, PC7 in);
// the PMD 85 ROM module sits on the second 8255 at F8-FB.
#include "pmd85.h"
#include "../../core/machine.h"
#include "../../core/hot_sections.h"
#include "../../cpu/i8080/i8080_adapter.h"
#include "../../platform/emulation_profile.h"
#include "../../platform/machine_images.h"
#include "vga_color.h"

#include <string.h>

// ---------------------------------------------------------------------
// Video brake. Mato's video circuit holds READY = VIDEO xor WO, sampled in
// T2 of every bus cycle, with VIDEO at half the CPU clock: a read waits one
// T-state when T2 falls on one phase, a write on the other. The cost of an
// instruction thus depends only on its bus cycles and on the T-state phase
// it starts on, which gives the 8080 core a table (i8080_set_cycle_adjust).
// The machine cycles are the webulator's I8080_MC table.
// ---------------------------------------------------------------------
enum { BUS_NONE = 0, BUS_READ, BUS_WRITE };

typedef struct {
    uint8_t count;
    uint8_t length[5];
    uint8_t kind[5];
} machine_cycles_t;

static void mc_set(machine_cycles_t *mc, const uint8_t *spec, unsigned count) {
    mc->count = (uint8_t)count;
    for (unsigned i = 0; i < count; ++i) {
        mc->length[i] = spec[i * 2];
        mc->kind[i] = spec[i * 2 + 1];
    }
}

#define R BUS_READ
#define W BUS_WRITE
#define I BUS_NONE
#define MC(...) do { static const uint8_t spec[] = { __VA_ARGS__ }; \
                     mc_set(mc, spec, sizeof spec / 2); } while (0)

// Machine cycles of an opcode; taken = a conditional CALL/RET that branches.
static void machine_cycles(unsigned op, int taken, machine_cycles_t *mc) {
    const unsigned lo = op & 7u, hi = (op >> 3) & 7u;
    if (op == 0x76u) { MC(4, R, 3, I); return; }                    // HLT
    if (op >= 0x40u && op < 0x80u) {                                // MOV
        if (lo == 6) MC(4, R, 3, R);
        else if (hi == 6) MC(4, R, 3, W);
        else MC(5, R);
        return;
    }
    if (op >= 0x80u && op < 0xc0u) {                                // ALU
        if (lo == 6) MC(4, R, 3, R); else MC(4, R);
        return;
    }
    if (op < 0x40u) {
        switch (lo) {
        case 0: MC(4, R); return;
        case 1: if (op & 8u) MC(4, R, 3, I, 3, I); else MC(4, R, 3, R, 3, R); return;
        case 2:
            if (op == 0x02u || op == 0x12u) MC(4, R, 3, W);
            else if (op == 0x0au || op == 0x1au) MC(4, R, 3, R);
            else if (op == 0x22u) MC(4, R, 3, R, 3, R, 3, W, 3, W);
            else if (op == 0x2au) MC(4, R, 3, R, 3, R, 3, R, 3, R);
            else if (op == 0x32u) MC(4, R, 3, R, 3, R, 3, W);
            else MC(4, R, 3, R, 3, R, 3, R);                        // LDA
            return;
        case 3: MC(5, R); return;
        case 4: case 5: if (hi == 6) MC(4, R, 3, R, 3, W); else MC(5, R); return;
        case 6: if (hi == 6) MC(4, R, 3, R, 3, W); else MC(4, R, 3, R); return;
        default: MC(4, R); return;
        }
    }
    switch (lo) {
    case 0: if (taken) MC(5, R, 3, R, 3, R); else MC(5, R); return;  // Rcc
    case 1:
        if (op == 0xe9u || op == 0xf9u) MC(5, R);                   // PCHL, SPHL
        else MC(4, R, 3, R, 3, R);                                  // RET, POP
        return;
    case 2: MC(4, R, 3, R, 3, R); return;                           // Jcc
    case 3:
        if (op == 0xc3u || op == 0xcbu) MC(4, R, 3, R, 3, R);
        else if (op == 0xd3u) MC(4, R, 3, R, 3, W);                 // OUT
        else if (op == 0xdbu) MC(4, R, 3, R, 3, R);                 // IN
        else if (op == 0xe3u) MC(4, R, 3, R, 3, R, 3, W, 5, W);     // XTHL
        else MC(4, R);                                              // XCHG, DI, EI
        return;
    case 4:                                                         // Ccc
        if (taken) MC(5, R, 3, R, 3, R, 3, W, 3, W); else MC(5, R, 3, R, 3, R);
        return;
    case 5:
        if (op & 8u) MC(5, R, 3, R, 3, R, 3, W, 3, W);              // CALL
        else MC(5, R, 3, W, 3, W);                                  // PUSH
        return;
    case 6: MC(4, R, 3, R); return;
    default: MC(5, R, 3, W, 3, W); return;                          // RST
    }
}

#undef MC
#undef R
#undef W
#undef I

static uint8_t cycle_adjust[512];
static uint8_t cycle_adjust_ready;

const uint8_t *mato_cycle_adjust(void) {
    if (cycle_adjust_ready) return cycle_adjust;
    for (unsigned entry = 0; entry < 512; ++entry) {
        const unsigned op = entry & 0xffu;
        const int taken = entry >= 256 &&
                          ((op & 0xc7u) == 0xc0u || (op & 0xc7u) == 0xc4u);
        machine_cycles_t mc;
        machine_cycles(op, taken, &mc);
        uint8_t nibbles = 0;
        for (unsigned phase = 0; phase < 2; ++phase) {
            unsigned t = phase, waits = 0;
            for (unsigned i = 0; i < mc.count; ++i) {
                if (mc.kind[i] != BUS_NONE) {
                    const unsigned video = (t + 1u) & 1u;
                    const unsigned wo = mc.kind[i] == BUS_WRITE;
                    if (!(video ^ wo)) { ++t; ++waits; }
                }
                t += mc.length[i];
            }
            // The core counts XCHG as 5 T-states; Mato's 8080 takes 4.
            unsigned nibble = waits + 1u - (op == 0xebu ? 1u : 0u);
            nibbles |= (uint8_t)(nibble << (phase * 4));
        }
        cycle_adjust[entry] = nibbles;
    }
    cycle_adjust_ready = 1;
    return cycle_adjust;
}

// ---------------------------------------------------------------------
// Machine
// ---------------------------------------------------------------------
static void mato_boot(void) {
    pmd85_select_variant(PMD85_VARIANT_MATO);
    pmd85_bus_init(pmd85_current_variant());
}

static void mato_read_input(void) {
    mato_keyboard_update();
}

// After reset the ROM shows from 0000h until the CPU runs above 7FFFh.
// Runs only right after reset, so it stays in flash.
static __attribute__((noinline)) uint32_t run_rom_mirrored(void) {
    uint32_t cycles = 0;
    while (cycles < PMD85_FRAME_TSTATES && pmd85_bus_rom_mirrored()) {
        int c = cpu_step();
        pmd85_bus_advance((uint32_t)c);
        cycles += (uint32_t)c;
        if (i8080_pc() >= 0x8000u) pmd85_bus_end_rom_mirror();
    }
    return cycles;
}

static int PICOM8_I8080_FUNC(mato_run_frame)(void) {
    uint32_t cycles = pmd85_bus_rom_mirrored() ? run_rom_mirrored() : 0;
    while (cycles < PMD85_FRAME_TSTATES) {
        emuprof_begin();
        int c = cpu_step();
        emuprof_phase(EMUPROF_DEVICES);
        pmd85_bus_advance((uint32_t)c);
        cycles += (uint32_t)c;
        emuprof_end();
    }
    video_publish();
    return (int)cycles;
}

static void mato_reset(int cold) {
    pmd85_bus_reset(cold);
}

// MAME's Mato drives LEDs from the system PIO's PC2 and PC3, like PMD 85.
static const machine_led_t mato_leds[] = {
    { "PC2", VGA_RGB4(3, 3, 0) },
    { "PC3", VGA_RGB4(3, 0, 0) },
};

const machine_iface_t mato_machine = {
    .name = "Maťo",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = PMD85_FPS,
    .cpu_hz = PMD85_CPU_HZ,
    .video = &pmd85_video_source,
    .prepare = mato_menu_prepare,
    .boot = mato_boot,
    .read_input = mato_read_input,
    .run_frame = mato_run_frame,
    .reset = mato_reset,
    .menu = &mato_menu,
    .tape_status = pmd85_tape_status,
    .leds = mato_leds,
    .led_count = 2,
    .led_state = pmd85_led_state,
    .image = &machine_image_mato,
};
