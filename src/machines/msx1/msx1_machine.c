#include "msx1.h"
#include "../../core/machine.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../platform/machine_images.h"

static void msx1_read_input(void) {
    msx1_keyboard_update();
}

static void msx1_reset(int cold) {
    msx1_bus_reset(cold);
}

const machine_iface_t msx1_machine = {
    .name = "MSX1 (PAL)",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = MSX1_FPS,
    .cpu_hz = MSX1_CPU_HZ,
    .video = &tms9918_video_source,
    .prepare = msx1_menu_prepare,
    .boot = msx1_bus_init,
    .read_input = msx1_read_input,
    .run_frame = msx1_run_frame,
    .reset = msx1_reset,
    .menu = &msx1_menu,
    .image = &machine_image_msx1,
};
