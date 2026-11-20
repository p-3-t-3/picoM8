#ifndef PICOM8_EMULATION_PROFILE_H
#define PICOM8_EMULATION_PROFILE_H
#include <stdint.h>

#ifndef PICOM8_PROFILE_8080
#define PICOM8_PROFILE_8080 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { EMUPROF_CPU, EMUPROF_BUS, EMUPROF_AUDIO, EMUPROF_DEVICES, EMUPROF_COUNT } emuprof_bucket_t;

#if PICOM8_PROFILE_8080
typedef struct {
    uint64_t cycles[EMUPROF_COUNT];
    uint32_t instructions, samples, elapsed_cycles, clock_hz, read_cost;
} emuprof_report_t;

// All measurement state belongs to Core 0. Read reports only from the paused
// runtime menu on Core 1. Normal builds compile every hook away.
extern uint32_t emuprof_countdown, emuprof_instructions;
extern int emuprof_sampling;
uint32_t emuprof_clock(void);
void emuprof_init(uint32_t clock_hz);
void emuprof_reset(void);
void emuprof_start_sample(void);
void emuprof_switch(emuprof_bucket_t bucket);
void emuprof_finish_sample(void);
void emuprof_frame_end(void);
int emuprof_get_report(emuprof_report_t *out);
void emuprof_show_menu(void);

static inline void emuprof_begin(void) {
    ++emuprof_instructions;
    if (!--emuprof_countdown) emuprof_start_sample();
}
static inline void emuprof_phase(emuprof_bucket_t bucket) {
    if (emuprof_sampling) emuprof_switch(bucket);
}
static inline void emuprof_end(void) {
    if (emuprof_sampling) emuprof_finish_sample();
}
#else
static inline void emuprof_init(uint32_t hz) { (void)hz; }
static inline void emuprof_reset(void) {}
static inline void emuprof_begin(void) {}
static inline void emuprof_phase(emuprof_bucket_t bucket) { (void)bucket; }
static inline void emuprof_end(void) {}
static inline void emuprof_frame_end(void) {}
#endif

#ifdef __cplusplus
}
#endif
#endif
