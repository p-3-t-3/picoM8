#include "../../src/platform/emulation_profile.h"
#include "../../src/platform/menu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t ticks, read_advance;
static unsigned messages, menus;
uint32_t emuprof_clock(void) { ticks += read_advance; return ticks; }
uint32_t picom8_perf_fps_x10(void) { return 500; }
uint32_t picom8_perf_load_percent(void) { return 42; }
void menu_message(const char *headline, const char *detail) {
    assert(strstr(headline, "No 8080") && strstr(detail, "5s")); ++messages;
}
int menu_select_list(const char *title, const char *unit, int count, int selected,
                     menu_row_fn row, void *ctx, unsigned flags) {
    assert(!strcmp(title, "8080 cost profile") && !strcmp(unit, "Core 0 samples"));
    assert(count == 9 && selected == 0 && flags == MENU_FLAG_CANCEL);
    static const char *const expected[] = {"40.0%", "20.0%", "33.3%", "6.6%"};
    for (int i = 0; i < count; ++i) {
        char line[64]; memset(line, 0xff, sizeof line);
        row(i, line, sizeof line, ctx);
        assert(memchr(line, 0, sizeof line));
        if (i < EMUPROF_COUNT) assert(strstr(line, expected[i]));
        if (i == 6) assert(strstr(line, "Batch:"));
    }
    ++menus;
    return MENU_NONE;
}

static void one_sample(void) {
    emuprof_countdown = 1;
    emuprof_begin(); assert(emuprof_sampling);
    ticks += 20; emuprof_phase(EMUPROF_BUS);
    ticks += 30; emuprof_phase(EMUPROF_CPU);
    ticks += 40; emuprof_phase(EMUPROF_DEVICES);
    ticks += 10; emuprof_phase(EMUPROF_AUDIO);
    ticks += 50; emuprof_end(); assert(!emuprof_sampling);
}

int main(void) {
    emuprof_report_t report;
    emuprof_init(10000);
    assert(!emuprof_get_report(&report));
    emuprof_show_menu(); assert(messages == 1 && !menus);
    one_sample();
    assert(emuprof_countdown >= 96 && emuprof_countdown <= 159);
    ticks = 29999; emuprof_frame_end(); assert(!emuprof_get_report(&report));
    ticks = 30000; emuprof_frame_end(); assert(emuprof_get_report(&report));
    assert(report.cycles[EMUPROF_CPU] == 60 && report.cycles[EMUPROF_BUS] == 30);
    assert(report.cycles[EMUPROF_AUDIO] == 50 && report.cycles[EMUPROF_DEVICES] == 10);
    assert(report.instructions == 1 && report.samples == 1 && report.elapsed_cycles == 30000);
    emuprof_show_menu(); assert(menus == 1);

    // Unsigned cycle-counter wrap must not lose a sampled interval or window.
    ticks = UINT32_MAX - 30u; emuprof_reset();
    uint32_t start = ticks;
    one_sample(); ticks = start + 30000u; emuprof_frame_end();
    assert(emuprof_get_report(&report) && report.elapsed_cycles == 30000);
    assert(report.cycles[EMUPROF_CPU] == 60 && report.samples == 1);

    // Inactive samples do not charge cycles, and sampling is sparse/variable.
    emuprof_reset();
    unsigned sampled = 0, first_stride = 0, varied = 0;
    for (unsigned i = 0; i < 1000; ++i) {
        emuprof_begin();
        if (emuprof_sampling) ++sampled;
        ticks += 10; emuprof_end();
        if (emuprof_countdown >= 96) {
            if (!first_stride) first_stride = emuprof_countdown;
            varied |= emuprof_countdown != first_stride;
        }
    }
    ticks += 30000; emuprof_frame_end();
    assert(emuprof_get_report(&report));
    assert(sampled >= 6 && sampled <= 12 && varied);
    assert(report.instructions == 1000 && report.samples == sampled);
    assert(report.cycles[EMUPROF_CPU] == sampled * 10u && !report.cycles[EMUPROF_BUS]);

    // Calibrated read overhead is removed; empty scopes cannot underflow.
    read_advance = 5; emuprof_init(10000);
    emuprof_begin(); emuprof_phase(EMUPROF_AUDIO); emuprof_end();
    ticks += 30000; emuprof_frame_end(); assert(emuprof_get_report(&report));
    assert(report.read_cost == 5 && !report.cycles[EMUPROF_CPU] && !report.cycles[EMUPROF_AUDIO]);
    emuprof_reset(); assert(!emuprof_get_report(&report));
    puts("8080 profiler: exclusive nested buckets, sparse sampling, rolling windows, cycle wrap, clock calibration and report menu passed");
    return 0;
}
