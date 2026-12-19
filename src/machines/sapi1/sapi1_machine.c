#include "sapi1.h"
#include "../../cpu/i8080/i8080_adapter.h"
#include "../../core/hot_sections.h"
#include "../../platform/machine_images.h"
#include "vga_color.h"

static int tape_status(machine_tape_status_t *status) {
    if (!sapi1 || !sapi1->installed[SAPI1_DSM] || !sapi1->tape.read) return 0;
    status->name = sapi1_storage_tape_name();
    status->percent = sapi1_tape_progress_percent();
    return 1;
}

static int PICOM8_I8080_FUNC(run_frame)(void) {
    uint64_t start = sapi1->cycles;
    sapi1->frame_target += SAPI1_CPU_HZ / 50;
    while (sapi1->cycles < sapi1->frame_target) sapi1_step();
    video_publish();
    return (int)(sapi1->cycles - start);
}

// ANK-1 indicators: SHIFT = output latch bit 5, ERR = bit 7, lit at 1
// (webulator ank1.js). MicroBASIC lights SHIFT only during part of its
// keyboard scan, so a lamp lit at any time in a frame stays on for three
// frames, like the webulator's 60 ms afterglow.
static const machine_led_t sapi1_leds[] = {
    { "SHIFT", VGA_RGB4(1, 3, 1) },
    { "ERR",   VGA_RGB4(3, 1, 1) },
};

static uint8_t led_state(void) {
    static uint8_t hold[2];
    if (!sapi1 || sapi1->config.keyboard_consul) return 0;
    uint8_t seen = (uint8_t)(sapi1->output | sapi1->output_seen);
    sapi1->output_seen = 0;
    uint8_t bits = 0;
    for (int i = 0; i < 2; ++i) {
        if (seen & (i ? 0x80u : 0x20u)) hold[i] = 3;
        if (hold[i]) { --hold[i]; bits |= (uint8_t)(1u << i); }
    }
    return bits;
}

const machine_iface_t sapi1_machine = {
    .name = "SAPI-1", .cpu_name = PICOM8_CPU_NAME,
    .fps = 50, .cpu_hz = SAPI1_CPU_HZ, .video = &sapi1_video_source,
    .prepare = sapi1_menu_prepare, .boot = sapi1_bus_boot,
    .read_input = sapi1_keyboard_update, .run_frame = run_frame,
    .reset = sapi1_bus_reset, .menu = &sapi1_menu, .tape_status = tape_status,
    .image = &machine_image_sapi1,
    .leds = sapi1_leds, .led_count = 2, .led_state = led_state,
};
