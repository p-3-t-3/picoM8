// =====================================================================
// mz800.h — Sharp MZ-800 (and its MZ-700 mode) in picoM8.
// ---------------------------------------------------------------------
// Ported from the MZ-800 webulator (~/Vyvoj/webulators/mz800), phase 1:
// standard 16 kB VRAM, 320x200 / 4 colours, MZ-700 40x25 text, SN76489
// and 8253 sound, MZF cassette. 640x200 is shown squeezed to 320 pixels
// until the VGA path gets a 640-pixel scanout (phase 2).
//
// RAM is the shared 64 kB machine_ram. ROMs (MZ-700 monitor 4 kB, IPL
// 8 kB, CGROM 4 kB) stay in flash. Only the 16 kB VRAM is on the heap,
// allocated after the machine is chosen.
//
// Timing: GDG pixel clock 17.734475 MHz, CPU = GDG / 5 = 3.546895 MHz.
// Line 1136 GDG ticks, frame 312 lines = 354432 ticks (50.04 Hz). The
// bus counts the beam in GDG ticks, so video signals are exact.
//
// Memory map (MZ-800 mode, power on):
//   0000-0FFF ROM monitor | RAM      1000-1FFF CGROM | RAM
//   8000-9FFF VRAM (320) / 8000-BFFF (640) | RAM
//   E000-FFFF ROM IPL | RAM
// MZ-700 mode: C000-CFFF CGRAM, D000-D7FF text, D800-DFFF colour,
// E000-E008 8255/8253/E008, E010-FFFF ROM.
//
// I/O: CC WF, CD RF, CE DMD/status, CF scroll (high byte = register),
// D0-D3 8255, D4-D7 8253, E0-E6 banking, F0 palette, F2 SN76489,
// FC-FF Z80 PIO.
// =====================================================================
#ifndef PICOM8_MZ800_H
#define PICOM8_MZ800_H

#include <stdint.h>
#include "../../core/machine.h"

#define MZ800_GDG_HZ        17734475u
#define MZ800_CPU_HZ        (MZ800_GDG_HZ / 5u)     // 3 546 895
#define MZ800_PSG_HZ        MZ800_CPU_HZ
#define MZ800_CKMS_HZ       (MZ800_GDG_HZ / 16u)    // 8253 counter 0
#define MZ800_FPS           50
#define MZ800_VRAM_SIZE     0x4000u

#define MZ800_LINE_TICKS    1136u
#define MZ800_FRAME_LINES   312u
#define MZ800_FRAME_TICKS   (MZ800_LINE_TICKS * MZ800_FRAME_LINES)

#define MZ800_SCREEN_W      320
#define MZ800_SCREEN_H      200
#define MZ800_KEY_COLUMNS   10

#ifdef __cplusplus
extern "C" {
#endif

// --- bus and frame (mz800_bus.c, Core 0 unless noted) -----------------
int  mz800_alloc_vram(void);            // Core 1, 0 = no RAM left
void mz800_release_vram(void);
void mz800_bus_init(void);
void mz800_bus_reset(int clear_ram);
int  mz800_run_frame(void);

// Rear-panel SW1: 1 = MZ-700, 0 = MZ-800. Read by the IPL on reset.
void mz800_set_sw1_mz700(int mz700);
int  mz800_sw1_mz700(void);

// Live state for the renderer on Core 1.
typedef struct {
    uint8_t dmd;
    uint8_t border;             // IGRB, CF06
    uint8_t palette[4];         // IGRB per pixel code
    uint16_t sof;               // scroll offset, 1/5 line units
    uint8_t sw, ssa, sea;       // scroll width, start, end
} mz800_gdg_view_t;
const uint8_t *mz800_vram(void);
void mz800_gdg_view(mz800_gdg_view_t *view);

#if defined(PICOM8_HOST_BUILD) && defined(MZ800_STATS)
typedef struct {
    uint32_t instructions, slow_read, slow_write, io_read, io_write, events;
    uint32_t irq_checks, reti_checks, pit0_sync, rebuild_map, rom_reads;
    uint32_t io_port[16];
    uint32_t slow_page[16], slow_mode700;
    uint32_t beep_ref_t;        // T-states with the beeper on, counted per instruction
    uint32_t slow_wpage[16], periph_read[16], periph_write[16], out_port[256];
    uint8_t io_port_id[16];
} mz800_stats_t;
extern mz800_stats_t mz800_stats;
#endif

// --- keyboard (mz800_keyboard.c) --------------------------------------
void    mz800_keyboard_update(void);
void    mz800_keyboard_reset(void);
uint8_t mz800_keyboard_column(uint8_t column);   // PB, active low

// --- cassette (mz800_tape.cpp) ----------------------------------------
// Core 1 (menu): NULL or an error text.
const char *mz800_tape_insert(const char *path);
void mz800_tape_eject(void);
int  mz800_tape_inserted(void);
const char *mz800_tape_name(void);
const char *mz800_tape_path(void);
int  mz800_tape_progress_percent(void);
int  mz800_tape_status(machine_tape_status_t *status);
// Core 0: the 8255 drives PC1 (write), PC3 (motor clock); PC4/PC5 read.
void    mz800_tape_reset(void);             // machine reset: stop and rewind
void    mz800_tape_port_c(uint8_t value);   // after each port C change
uint8_t mz800_tape_port_c_inputs(void);     // PC4 motor, PC5 data
extern uint8_t mz800_tape_running;          // motor on and tape playing
void    mz800_tape_advance(uint32_t tstates);

// Fast load for the ROM trap: 1 = header pending, 2 = first data copy
// pending, 0 = leave the tape to the waveform.
int  mz800_tape_fast_block(void);
const uint8_t *mz800_tape_header(void);
uint32_t mz800_tape_data_size(void);
int  mz800_tape_read(uint32_t offset, uint8_t *dst, uint32_t len);
void mz800_tape_skip_header(void);
void mz800_tape_skip_data(void);

// Cassette speed (menu "Turbo kazety"):
//   MZ800_TAPE_REAL    real time;
//   MZ800_TAPE_FAST    the frame loop runs unpaced while the motor turns;
//   MZ800_TAPE_INSTANT plus the ROM's RDINF/RDDAT copy the MZF directly.
enum { MZ800_TAPE_REAL = 0, MZ800_TAPE_FAST, MZ800_TAPE_INSTANT };
int  mz800_fps(void);
void mz800_set_tape_mode(int mode);
int  mz800_tape_mode(void);

// --- video and menu ---------------------------------------------------
extern const video_source_t mz800_video_source;
extern const machine_menu_t mz800_menu;
int mz800_menu_prepare(void);

// --- built-in ROMs (rom_mz800_*.c) ------------------------------------
extern const uint8_t mz800_rom_monitor[4096];   // 0000-0FFF, MZ-700 monitor
extern const uint8_t mz800_rom_ipl[8192];       // E000-FFFF
extern const uint8_t mz800_rom_cg[4096];        // character generator

#ifdef __cplusplus
}
#endif

#endif
