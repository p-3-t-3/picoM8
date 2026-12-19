// Strojová tabulka Ondry SPO 186.
#include "ondra.h"
#include "../../core/machine.h"
#include "../../core/picom8_sections.h"
#include "../../cpu/z80/z80_adapter.h"

#if defined(PICOM8_ENABLE_TAPE) && PICOM8_ENABLE_TAPE
#include "tape_files.h"
#endif
#include "../../platform/machine_images.h"
#include "vga_color.h"

#define VIDEO_START_TSTATES (40 * 128)
#define FRAME_TSTATES       (312 * 128)
static uint64_t snapshot_frames, snapshot_tstates;
void ondra_snapshot_get_time(uint64_t *tstates, uint64_t *frames) {
    *tstates = snapshot_tstates; *frames = snapshot_frames;
}
void ondra_snapshot_set_time(uint64_t tstates, uint64_t frames) {
    snapshot_tstates = tstates; snapshot_frames = frames;
}

#ifdef PICOM8_HOST_BUILD
// Hostitelský běh nemá SD ani menu: jede rovnou vestavěná Tesla V5.
extern const uint8_t ondra_tesla_v5_a[2048];
extern const uint8_t ondra_tesla_v5_b[2048];

static void ondra_boot(void) {
    ondra_snapshot_set_time(0, 0);
    ondra_bus_init(ondra_tesla_v5_a, 2048, ondra_tesla_v5_b, 2048);
}
#else
// EPROM vybere ondra_menu_prepare() na Core 1 ještě před bootem.
#define ondra_boot ondra_boot_selected
#endif

static inline void devices_advance(uint32_t tstates) {
    ondra_bus_advance(tstates);
}

static int PICOM8_Z80_FUNC(ondra_run_frame)(void) {
    cpu_interrupt(0, 0xFF);

    int cycles = 0;
    while (cycles < VIDEO_START_TSTATES) {
        int c = cpu_step();
        snapshot_tstates += (uint32_t)c;
        devices_advance((uint32_t)c);
        cycles += c;
    }

    // Stav obrazu se odebírá ve chvíli, kdy na skutečném stroji začne
    // obrazová DMA číst VRAM. Kreslí se pak až na Core 1.
    video_publish();

    if (ondra_take_nmi()) cpu_interrupt(1, 0xFF);

    // Obrazová DMA krátí procesoru příděl taktů: čím víc řádků, tím míň
    // instrukcí se do snímku vejde.
    int target = ondra_video_enabled()
               ? (312 - (int)ondra_video_rows()) * 128
               : FRAME_TSTATES;
    while (cycles < target) {
        int c = cpu_step();
        snapshot_tstates += (uint32_t)c;
        devices_advance((uint32_t)c);
        cycles += c;
    }
    if (cycles < FRAME_TSTATES)
        devices_advance((uint32_t)(FRAME_TSTATES - cycles));
    ++snapshot_frames;
    return cycles;
}

int ondra_reset_frame(void) {
    ondra_bus_reset_audio_latch();
    devices_advance(FRAME_TSTATES);
    video_publish();
    ++snapshot_frames;
    return FRAME_TSTATES;
}

void ondra_keyboard_update(void);

static void ondra_read_input(void) {
    ondra_keyboard_update();
}

static void ondra_reset(int cold) {
    ondra_snapshot_set_time(0, 0);
#if defined(PICOM8_ENABLE_TAPE) && PICOM8_ENABLE_TAPE
    ondra_tape_file_stop();
#endif
    ondra_bus_reset(cold);
}

// Green LED1 and yellow LED2, as in the webulator.
static const machine_led_t ondra_leds[] = {
    { "LED1", VGA_RGB4(0, 3, 0) },
    { "LED2", VGA_RGB4(3, 3, 0) },
};

const machine_iface_t ondra_machine = {
    .name = "Ondra SPO 186",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = ONDRA_FPS,
    .cpu_hz = ONDRA_CPU_HZ,
    .video = &ondra_video_source,
#ifndef PICOM8_HOST_BUILD
    .prepare = ondra_menu_prepare,
#endif
    .boot = ondra_boot,
    .read_input = ondra_read_input,
    .run_frame = ondra_run_frame,
    .reset = ondra_reset,
    .nmi = ondra_request_nmi,
#ifndef PICOM8_HOST_BUILD
    .menu = &ondra_menu,
    .tape_status = ondra_tape_status,
#endif
    .image = &machine_image_ondra,
    .leds = ondra_leds, .led_count = 2, .led_state = ondra_led_state,
};
