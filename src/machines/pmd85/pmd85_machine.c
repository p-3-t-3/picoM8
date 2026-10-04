#include "pmd85.h"
#include "../../core/machine.h"
#include "../../cpu/i8080/i8080_adapter.h"

static const pmd85_variant_t pmd85_variants[PMD85_VARIANT_COUNT] = {
    {
        .id = PMD85_VARIANT_1,
        .name = "PMD 85.1",
        .video_mode = PMD85_VIDEO_COLOR,
    },
};

const pmd85_variant_t *pmd85_default_variant(void) {
    return &pmd85_variants[PMD85_VARIANT_1];
}

static void pmd85_boot(void) {
    pmd85_bus_init(pmd85_default_variant());
}

static void pmd85_read_input(void) {
    pmd85_keyboard_update();
}

static int pmd85_run_frame(void) {
    uint32_t cycles = 0;
    while (cycles < PMD85_FRAME_TSTATES) {
        int c = cpu_step();
        pmd85_bus_advance((uint32_t)c);
        cycles += (uint32_t)c;
    }
    video_publish();
    return (int)cycles;
}

static void pmd85_reset(int cold) {
    pmd85_bus_reset(cold);
}

const machine_iface_t pmd85_machine = {
    .name = "PMD 85.1",
    .cpu_name = PICOM8_CPU_NAME,
    .fps = PMD85_FPS,
    .cpu_hz = PMD85_CPU_HZ,
    .video = &pmd85_video_source,
    .prepare = pmd85_menu_prepare,
    .boot = pmd85_boot,
    .read_input = pmd85_read_input,
    .run_frame = pmd85_run_frame,
    .reset = pmd85_reset,
    .menu = &pmd85_menu,
};
