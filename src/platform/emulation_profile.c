#include "emulation_profile.h"
#if PICOM8_PROFILE_8080
#include <string.h>
#include "../core/hot_sections.h"

uint32_t emuprof_countdown = 1, emuprof_instructions;
int emuprof_sampling;
static uint32_t clock_hz, read_cost, phase_start, window_start, random_state = 1;
static emuprof_bucket_t phase;
static uint64_t cycles[EMUPROF_COUNT];
static uint32_t samples;
static emuprof_report_t report;
static int ready;

void emuprof_reset(void) {
    memset(cycles, 0, sizeof cycles);
    emuprof_sampling = 0;
    emuprof_countdown = 1;
    emuprof_instructions = samples = 0;
    ready = 0;
    window_start = emuprof_clock();
}

void emuprof_init(uint32_t hz) {
    clock_hz = hz;
    read_cost = UINT32_MAX;
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t begin = emuprof_clock();
        uint32_t elapsed = emuprof_clock() - begin;
        if (elapsed < read_cost) read_cost = elapsed;
    }
    emuprof_reset();
}

void PICOM8_HOT_FUNC(emuprof_start_sample)(void) {
    emuprof_sampling = 1;
    phase = EMUPROF_CPU;
    phase_start = emuprof_clock();
}

static inline void account(uint32_t end) {
    uint32_t elapsed = end - phase_start;
    if (elapsed > read_cost) cycles[phase] += elapsed - read_cost;
}

void PICOM8_HOT_FUNC(emuprof_switch)(emuprof_bucket_t next) {
    account(emuprof_clock());
    phase = next;
    // Exclude counter bookkeeping from the next measured interval.
    phase_start = emuprof_clock();
}

void PICOM8_HOT_FUNC(emuprof_finish_sample)(void) {
    account(emuprof_clock());
    emuprof_sampling = 0;
    ++samples;
    random_state = random_state * 1664525u + 1013904223u;
    // Vary the stride to avoid repeatedly sampling one opcode in a ROM loop.
    emuprof_countdown = 96u + ((random_state >> 24) & 63u);
}

void emuprof_frame_end(void) {
    uint32_t now = emuprof_clock(), elapsed = now - window_start;
    if ((uint64_t)elapsed < (uint64_t)clock_hz * 3u) return;
    if (samples) {
        memcpy(report.cycles, cycles, sizeof cycles);
        report.instructions = emuprof_instructions;
        report.samples = samples;
        report.elapsed_cycles = elapsed;
        report.clock_hz = clock_hz;
        report.read_cost = read_cost;
        ready = 1;
    }
    memset(cycles, 0, sizeof cycles);
    emuprof_instructions = samples = 0;
    window_start = now;
}

int emuprof_get_report(emuprof_report_t *out) {
    if (!ready || !out) return 0;
    *out = report;
    return 1;
}
#endif
