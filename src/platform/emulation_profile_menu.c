#include "emulation_profile.h"
#if PICOM8_PROFILE_8080
#include "menu.h"
#include <stdio.h>

static void profile_row(int row, char *line, size_t size, void *ctx) {
    const emuprof_report_t *r = (const emuprof_report_t *)ctx;
    static const char *const names[] = {"CPU execution", "Bus / I-O", "Audio timing", "Tape / devices"};
    uint64_t total = 0;
    for (unsigned i = 0; i < EMUPROF_COUNT; ++i) total += r->cycles[i];
    if (row < EMUPROF_COUNT) {
        unsigned share = total ? (unsigned)(r->cycles[row] * 1000u / total) : 0;
        snprintf(line, size, "%-16s %u.%u%%", names[row], share / 10u, share % 10u);
    } else if (row == 4) {
        uint32_t ips = r->elapsed_cycles ? (uint32_t)((uint64_t)r->instructions * r->clock_hz / r->elapsed_cycles) : 0;
        snprintf(line, size, "Steps/s: %lu | Samples: %lu", (unsigned long)ips, (unsigned long)r->samples);
    } else if (row == 5) {
        unsigned ms = r->clock_hz ? (unsigned)((uint64_t)r->elapsed_cycles * 1000u / r->clock_hz) : 0;
        snprintf(line, size, "Window: %u.%03us | Clock: %luMHz", ms / 1000, ms % 1000,
                 (unsigned long)(r->clock_hz / 1000000u));
    } else if (row == 6) {
#if PICOM8_AUDIO_BATCH
        const char *batch = "ON";
#else
        const char *batch = "OFF";
#endif
        snprintf(line, size, "Timer: %lu cycles | Batch: %s", (unsigned long)r->read_cost, batch);
    }
    else if (row == 7) snprintf(line, size, "Shares of sampled Core 0 work");
    else {
        uint32_t fps = picom8_perf_fps_x10();
        snprintf(line, size, "FPS: %lu.%lu | Load: %lu%% (profile)",
                 (unsigned long)(fps / 10), (unsigned long)(fps % 10),
                 (unsigned long)picom8_perf_load_percent());
    }
}

void emuprof_show_menu(void) {
    emuprof_report_t report;
    if (!emuprof_get_report(&report)) {
        menu_message("No 8080 profile yet", "Run SAPI-1/PMD for 5s, then reopen");
        return;
    }
    menu_select_list("8080 cost profile", "Core 0 samples", 9, 0,
                     profile_row, &report, MENU_FLAG_CANCEL);
}
#endif
