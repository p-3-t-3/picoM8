#ifndef SN76489_H
#define SN76489_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Melodik pro Ondru pouziva SN76489 s krystalem 4 MHz.
#define SN76489_CLOCK_HZ 4000000u
#define SN76489_SAMPLE_HZ 31250u

#ifndef PICOM8_AUDIO_BATCH
#define PICOM8_AUDIO_BATCH 0
#endif

typedef struct {
    uint16_t registers[8];
    uint8_t latched_register;
    uint32_t noise_shift_register, write_count;
    int last_write;
    uint32_t tone_phases[3], noise_phase; /* Q0.32, webulator polarity. */
} sn76489_snapshot_t;
void sn76489_get_snapshot(sn76489_snapshot_t *state);
void sn76489_set_snapshot(const sn76489_snapshot_t *state);

void sn76489_reset(void);
void sn76489_write(uint8_t value);
void sn76489_set_ondra_sources(uint8_t tone, uint8_t cassette_level);
void sn76489_tape_monitor_set(uint8_t active, uint8_t level);
void sn76489_cassette_reset(uint8_t cassette_level);
void sn76489_cassette_advance(uint8_t cassette_level, uint32_t tstates);
void sn76489_pmd85_reset(void);
// Bit 0/1: PMD 85 1 kHz/4 kHz tones; bit 3: direct speaker level (Mato).
void sn76489_pmd85_set_bits(uint8_t bits);
void sn76489_pmd85_advance(uint32_t tstates);
/* CPU-timed fixed-frequency machine beeper (for example ANK-1). */
void sn76489_beeper_reset(uint32_t cpu_hz, uint32_t tone_hz);
void sn76489_beeper_advance(uint8_t active, uint32_t tstates);
// Change the beeper pitch at an instruction boundary (MZ-800 8253 OUT0).
void sn76489_beeper_set_tone(uint32_t tone_hz);
// Input clock in Hz (default SN76489_CLOCK_HZ); 0 restores the default.
void sn76489_set_clock(uint32_t clock_hz);

#if PICOM8_AUDIO_BATCH
typedef struct {
    uint32_t pending;
    uint8_t active, edge;
} sn76489_audio_batch_t;
// Emulation-core-owned clocks. Sound changes preserve instruction boundaries;
// sample generation/FIFO access continue through the synchronized mixer.
extern sn76489_audio_batch_t sn76489_pmd85_batch, sn76489_beeper_batch,
                             sn76489_cassette_batch;
void sn76489_pmd85_flush(void);
void sn76489_beeper_flush(void);
void sn76489_cassette_flush(void);
void sn76489_audio_flush(void);
static inline void sn76489_pmd85_clock(uint32_t tstates) {
    sn76489_pmd85_batch.pending += tstates;
    if (sn76489_pmd85_batch.pending >= 128u || sn76489_pmd85_batch.edge)
        sn76489_pmd85_flush();
}
static inline void sn76489_beeper_clock(uint8_t active, uint32_t tstates) {
    active = active != 0;
    if (active != sn76489_beeper_batch.active) sn76489_beeper_flush();
    sn76489_beeper_batch.active = active;
    sn76489_beeper_batch.pending += tstates;
    if (sn76489_beeper_batch.pending >= 128u) sn76489_beeper_flush();
}
// Ondra cassette output and built-in tone. Tone changes flush through
// sn76489_set_ondra_sources(); a level change flushes here.
static inline void sn76489_cassette_clock(uint8_t level, uint32_t tstates) {
    level = level != 0;
    if (level != sn76489_cassette_batch.active) sn76489_cassette_flush();
    sn76489_cassette_batch.active = level;
    sn76489_cassette_batch.pending += tstates;
    if (sn76489_cassette_batch.pending >= 128u) sn76489_cassette_flush();
}
#else
static inline void sn76489_cassette_clock(uint8_t level, uint32_t tstates) { sn76489_cassette_advance(level, tstates); }
static inline void sn76489_pmd85_clock(uint32_t tstates) { sn76489_pmd85_advance(tstates); }
static inline void sn76489_beeper_clock(uint8_t active, uint32_t tstates) { sn76489_beeper_advance(active, tstates); }
static inline void sn76489_audio_flush(void) {}
#endif

// Inicializuje PWM výstup a periodický generátor vzorků.
// Volat z Core 1, aby audio IRQ nezatěžovalo emulaci Z80 na Core 0.
void sn76489_audio_init(unsigned int gpio_pin);
void sn76489_set_master_volume(uint8_t volume); // 0..255
void sn76489_audio_suspend(void);
void sn76489_audio_resume(void);

#ifdef __cplusplus
}
#endif

#endif
