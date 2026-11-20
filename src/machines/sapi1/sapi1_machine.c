#include "sapi1.h"
#include "../../cpu/i8080/i8080_adapter.h"
#include "../../core/hot_sections.h"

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

const machine_iface_t sapi1_machine = {
    .name = "SAPI-1", .cpu_name = PICOM8_CPU_NAME,
    .fps = 50, .cpu_hz = SAPI1_CPU_HZ, .video = &sapi1_video_source,
    .prepare = sapi1_menu_prepare, .boot = sapi1_bus_boot,
    .read_input = sapi1_keyboard_update, .run_frame = run_frame,
    .reset = sapi1_bus_reset, .menu = &sapi1_menu, .tape_status = tape_status
};
