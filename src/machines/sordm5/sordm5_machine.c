#include "sordm5.h"
#include "../../core/machine.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../platform/machine_images.h"

static void sordm5_read_input(void) {
    sordm5_keyboard_update();
}

static void sordm5_reset(int cold) {
    sordm5_bus_reset(cold);
}

const machine_iface_t sordm5_machine = {
    .name = "SORD M5",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = SORDM5_FPS,
    .fps_now = sordm5_fps,
    .cpu_hz = SORDM5_CPU_HZ,
    .video = &tms9918_video_source,
    .prepare = sordm5_menu_prepare,
    .boot = sordm5_bus_init,
    .read_input = sordm5_read_input,
    .run_frame = sordm5_run_frame,
    .reset = sordm5_reset,
    .menu = &sordm5_menu,
    .image = &machine_image_sordm5,
};
