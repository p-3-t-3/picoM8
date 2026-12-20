#include "pmd85.h"
#include "../../core/machine.h"
#include "../../core/hot_sections.h"
#include "../../cpu/i8080/i8080_adapter.h"
#include "../../platform/emulation_profile.h"
#include "../../platform/machine_images.h"
#include "vga_color.h"

static const pmd85_variant_t pmd85_variants[PMD85_VARIANT_COUNT] = {
    {
        .id = PMD85_VARIANT_1,
        .name = "PMD 85-1",
        .video_mode = PMD85_VIDEO_COLOR,
        .monitor_file = "monit1.rom", .module_file = "basic1.rmm",
        .monitor_size = 0x1000, .all_ram = 0,
    },
    {
        .id = PMD85_VARIANT_2, .name = "PMD 85-2",
        .video_mode = PMD85_VIDEO_COLOR,
        .monitor_file = "monit2.rom", .module_file = "basic2.rmm",
        .monitor_size = 0x1000, .all_ram = 0,
    },
    {
        .id = PMD85_VARIANT_2A, .name = "PMD 85-2A",
        .video_mode = PMD85_VIDEO_COLOR,
        .monitor_file = "monit2A.rom", .module_file = "basic2A.rmm",
        .monitor_size = 0x1000, .all_ram = 1,
    },
    {
        .id = PMD85_VARIANT_3, .name = "PMD 85-3",
        .video_mode = PMD85_VIDEO_COLOR3,
        .monitor_file = "monit3.rom", .module_file = "basic3.rmm",
        .monitor_size = 0x2000, .all_ram = 1,
    },
    {
        .id = PMD85_VARIANT_MATO, .name = "Maťo",
        .video_mode = PMD85_VIDEO_MATO_WHITE,
        .monitor_file = "mato.rom", .module_file = NULL,
        .monitor_size = PMD85_MATO_ROM_SIZE, .all_ram = 0,
    },
};

static pmd85_variant_id_t selected_variant = PMD85_VARIANT_1;

const pmd85_variant_t *pmd85_variant_get(pmd85_variant_id_t id) {
    return id >= 0 && id < PMD85_VARIANT_COUNT ? &pmd85_variants[id] : NULL;
}

const pmd85_variant_t *pmd85_current_variant(void) {
    return &pmd85_variants[selected_variant];
}

int pmd85_select_variant(pmd85_variant_id_t id) {
    if (!pmd85_variant_get(id)) return 0;
    selected_variant = id;
    return 1;
}

const pmd85_variant_t *pmd85_default_variant(void) {
    return &pmd85_variants[PMD85_VARIANT_1];
}

static void pmd85_boot(void) {
    pmd85_bus_init(pmd85_current_variant());
}

static void pmd85_read_input(void) {
    pmd85_keyboard_update();
}

static int PICOM8_I8080_FUNC(pmd85_run_frame)(void) {
    uint32_t cycles = 0;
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

static void pmd85_reset(int cold) {
    pmd85_bus_reset(cold);
}

// Named after the PIO pins; colours are a guess until checked on hardware.
static const machine_led_t pmd85_leds[] = {
    { "PC2", VGA_RGB4(3, 3, 0) },
    { "PC3", VGA_RGB4(3, 0, 0) },
};

const machine_iface_t pmd85_machine = {
    .name = "PMD 85",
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
    .tape_status = pmd85_tape_status,
    .leds = pmd85_leds,
    .led_count = 2,
    .led_state = pmd85_led_state,
    .image = &machine_image_pmd85,
};
