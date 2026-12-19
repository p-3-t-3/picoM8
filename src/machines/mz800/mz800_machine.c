#include "mz800.h"
#include "../../core/machine.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../platform/machine_images.h"

static void mz800_read_input(void) {
    mz800_keyboard_update();
}

// Tape turbo, as in the webulator: the ROM times the pulses itself, so
// the whole machine runs faster while the motor turns and the cassette's
// timing relative to the CPU stays exact. A high fps leaves Core 0's
// frame pacing nothing to wait for.
#define MZ800_TURBO_FPS 1000

int mz800_fps(void) {
    return mz800_tape_mode() != MZ800_TAPE_REAL && mz800_tape_running
        ? MZ800_TURBO_FPS : MZ800_FPS;
}

static void mz800_reset(int cold) {
    mz800_bus_reset(cold);
}

const machine_iface_t mz800_machine = {
    .name = "Sharp MZ-800",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = MZ800_FPS,
    .fps_now = mz800_fps,
    .cpu_hz = MZ800_CPU_HZ,
    .video = &mz800_video_source,
    .prepare = mz800_menu_prepare,
    .boot = mz800_bus_init,
    .read_input = mz800_read_input,
    .run_frame = mz800_run_frame,
    .reset = mz800_reset,
    .menu = &mz800_menu,
    .tape_status = mz800_tape_status,
    .image = &machine_image_mz800,
};
