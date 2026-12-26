// SN76489 — tři tónové kanály + šum, PWM audio pro RP2040/RP2350.
// Zápisy registrů provádí Core 0. Generátor vzorků běží přes timer IRQ
// registrované na Core 1, takže nezpomaluje hlavní Z80 smyčku.
#include "sn76489.h"
#include "../core/hot_sections.h"

#include "pico/stdlib.h"
#include "pico/time.h"
#include "pico/critical_section.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "ay8910.h"

#include <stdbool.h>
#include <string.h>

#ifndef PICOM8_SOUND_ACTIVE_LOW
#define PICOM8_SOUND_ACTIVE_LOW 0
#endif

#ifndef PICOM8_SOUND_SILENCE_RAMP_STEP
#define PICOM8_SOUND_SILENCE_RAMP_STEP 2u
#endif

#define ONDRA_CASSETTE_CPU_HZ 2000000u
#define ONDRA_CASSETTE_TSTATES_PER_SAMPLE \
    (ONDRA_CASSETTE_CPU_HZ / SN76489_SAMPLE_HZ)
#define ONDRA_CASSETTE_MIX_HIGH 384u
#define ONDRA_TONE_MIX_HIGH 384
// Multivibrator V15/V16 (webulator model, advice of Milan Ptáček): every
// change of the tone latch to a non-zero tone fires one positive half-sine
// pulse of 0.2 ms; a tone still held afterwards runs free at its pitch.
#define ONDRA_BURST_TSTATES 400u            // 0.2 ms at 2 MHz
#define ONDRA_BURST_SHIFT 3u                // pulse table step: 8 T-states

#define SAMPLE_FIFO_SIZE 2048u
#define SAMPLE_FIFO_MASK (SAMPLE_FIFO_SIZE - 1u)

#define PMD85_BEEPER_CPU_HZ 2048000u
#define PMD85_BEEPER_MIX_HIGH 512
#define PMD85_BEEPER_1K_STEP \
    ((uint32_t)(((uint64_t)1000u << 32) / PMD85_BEEPER_CPU_HZ))
#define PMD85_BEEPER_4K_STEP \
    ((uint32_t)(((uint64_t)4000u << 32) / PMD85_BEEPER_CPU_HZ))

#if ONDRA_CASSETTE_TSTATES_PER_SAMPLE != 64u
#error "Ondra cassette timing expects 64 T-states per audio sample"
#endif

typedef struct {
    volatile uint16_t tone_period[3];   // 10 bitu, 0 se chova jako 0x400
    volatile uint8_t volume[4];         // 0 = maximum, 15 = ticho
    volatile uint8_t noise_ctrl;        // bit2 white, bity1..0 frekvence
    volatile uint8_t latched_reg;
    uint32_t write_count;
    int last_write;

    uint32_t tone_phase[3];
    uint32_t tone_step[3];
    uint16_t cached_period[3];

    uint64_t noise_phase;
    uint64_t noise_step;
    uint8_t cached_noise_ctrl;
    uint32_t lfsr;
    uint8_t noise_out;

    uint pwm_slice;
    uint pwm_channel;
    uint16_t pwm_level;
    uint8_t master_volume;
    volatile uint8_t ondra_tone;
    volatile uint8_t ondra_cassette;
    volatile uint8_t tape_monitor_active;
    volatile uint8_t tape_monitor_level;
    uint8_t cassette_phase_tstates;
    int32_t ondra_mix_accum;
    uint32_t ondra_phase;
    uint16_t ondra_burst_t;     // T-states into the pulse; BURST = none
    volatile uint8_t pmd85_bits;
    volatile uint8_t pmd85_pending_bits;
    volatile uint8_t pmd85_bits_dirty;
    uint32_t pmd85_sample_accum;
    uint32_t pmd85_sample_cycles_left;
    uint32_t pmd85_phase_1k;
    uint32_t pmd85_phase_4k;
    repeating_timer_t timer;
    bool audio_started;
    bool audio_suspended;
    bool suspend_valid;
} sn76489_state_t;

// Vzorky vestavěného zvuku stroje: u Ondry tón a cassette OUT, u PMD 85
// beeper. Běží vždy jen jeden stroj, takže FIFO je jedno pro všechny.
// Leží mimo psg, aby ho suspend/resume zbytečně nekopíroval.
typedef struct {
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint32_t overrun;
    volatile uint32_t underrun;
    int16_t last_sample;
    int16_t data[SAMPLE_FIFO_SIZE];
} sample_fifo_t;

static sn76489_state_t psg;
static sn76489_state_t psg_suspended;
static sample_fifo_t fifo;
static critical_section_t psg_lock;
static bool psg_lock_ready;
#if PICOM8_AUDIO_BATCH
sn76489_audio_batch_t sn76489_pmd85_batch, sn76489_beeper_batch,
                      sn76489_cassette_batch;
static void reset_audio_batches(void) {
    memset(&sn76489_pmd85_batch, 0, sizeof sn76489_pmd85_batch);
    memset(&sn76489_beeper_batch, 0, sizeof sn76489_beeper_batch);
    memset(&sn76489_cassette_batch, 0, sizeof sn76489_cassette_batch);
}
#endif

// Přibližná amplitudová tabulka po 2 dB. Poslední hodnota je ticho.
static const uint16_t volume_table[16] = {
    1024, 813, 646, 513, 407, 323, 257, 204,
    162, 129, 102, 81, 64, 51, 40, 0
};


static inline uint16_t pwm_drive_level(uint16_t sample) {
    return PICOM8_SOUND_ACTIVE_LOW ? (uint16_t)(255u - sample) : sample;
}

static inline uint16_t pwm_silence_level(void) {
    return pwm_drive_level(128u);
}

static inline void psg_lock_enter(void) {
    if (psg_lock_ready) critical_section_enter_blocking(&psg_lock);
}

static inline void psg_lock_exit(void) {
    if (psg_lock_ready) critical_section_exit(&psg_lock);
}

static inline void pwm_set_tracked_level(uint16_t level) {
    psg.pwm_level = level;
    pwm_set_chan_level(psg.pwm_slice, psg.pwm_channel, level);
}

static inline void pwm_ramp_toward_silence(void) {
    uint16_t off = pwm_silence_level();
    uint16_t level = psg.pwm_level;
    if (level == off) return;

    if (level < off) {
        uint16_t delta = (uint16_t)(off - level);
        level = (delta <= PICOM8_SOUND_SILENCE_RAMP_STEP)
                    ? off
                    : (uint16_t)(level + PICOM8_SOUND_SILENCE_RAMP_STEP);
    } else {
        uint16_t delta = (uint16_t)(level - off);
        level = (delta <= PICOM8_SOUND_SILENCE_RAMP_STEP)
                    ? off
                    : (uint16_t)(level - PICOM8_SOUND_SILENCE_RAMP_STEP);
    }

    pwm_set_tracked_level(level);
}

static inline bool channel_audible(int ch) {
    return psg.master_volume && ((psg.volume[ch] & 15u) != 15u);
}

// An ultrasonic tone (step 0) still outputs a level that follows its
// volume register, so every channel with volume < 15 counts.
static inline bool audio_audible(void) {
    return channel_audible(0) || channel_audible(1) ||
           channel_audible(2) || channel_audible(3);
}

static inline int16_t ondra_mix_from_accum(int32_t accum) {
    if (accum >= 0)
        return (int16_t)((accum + (ONDRA_CASSETTE_TSTATES_PER_SAMPLE / 2u)) /
                         ONDRA_CASSETTE_TSTATES_PER_SAMPLE);
    return (int16_t)-(((-accum) + (ONDRA_CASSETTE_TSTATES_PER_SAMPLE / 2u)) /
                      ONDRA_CASSETTE_TSTATES_PER_SAMPLE);
}

// Q0.32 phase step per T-state for each Ondra tone; precomputed because the
// cassette mixer needs it for every chunk and RP2040 has no 64-bit divider.
#define ONDRA_TONE_STEP(hz) \
    ((uint32_t)(((uint64_t)(hz) << 32) / ONDRA_CASSETTE_CPU_HZ))
static const uint32_t PICOM8_HOT_DATA ondra_tone_steps[8] = {
    0, ONDRA_TONE_STEP(384), ONDRA_TONE_STEP(606), ONDRA_TONE_STEP(827),
    ONDRA_TONE_STEP(1366), ONDRA_TONE_STEP(1508), ONDRA_TONE_STEP(1615),
    ONDRA_TONE_STEP(1753)
};

static inline uint32_t ondra_tone_step_per_tstate(uint8_t tone) {
    return ondra_tone_steps[tone & 7u];
}

// Pulse amplitude for each 8 T-state step: 384 * sin(pi * (i + 0.5) / 50).
static const int16_t PICOM8_HOT_DATA
ondra_burst_shape[ONDRA_BURST_TSTATES >> ONDRA_BURST_SHIFT] = {
    12, 36, 60, 84, 107, 130, 153, 174, 195, 216,
    235, 254, 272, 288, 303, 318, 331, 342, 352, 361,
    369, 375, 379, 382, 384, 384, 382, 379, 375, 369,
    361, 352, 342, 331, 318, 303, 288, 272, 254, 235,
    216, 195, 174, 153, 130, 107, 84, 60, 36, 12,
};

// The pulse for up to `left` T-states; returns the T-states it used. When
// it ends, the free-running square wave starts with its low half.
static inline uint32_t ondra_burst_run(uint32_t left) {
    uint32_t used = 0;
    while (left && psg.ondra_burst_t < ONDRA_BURST_TSTATES) {
        uint32_t t = psg.ondra_burst_t;
        uint32_t step_left = (1u << ONDRA_BURST_SHIFT) -
                             (t & ((1u << ONDRA_BURST_SHIFT) - 1u));
        uint32_t part = left < step_left ? left : step_left;
        psg.ondra_mix_accum +=
            (int32_t)ondra_burst_shape[t >> ONDRA_BURST_SHIFT] * (int32_t)part;
        psg.ondra_burst_t = (uint16_t)(t + part);
        used += part;
        left -= part;
    }
    if (psg.ondra_burst_t >= ONDRA_BURST_TSTATES && used) psg.ondra_phase = 0;
    return used;
}

static inline void sample_fifo_clear(void) {
    fifo.head = 0;
    fifo.tail = 0;
    fifo.overrun = 0;
    fifo.underrun = 0;
    fifo.last_sample = 0;
}

static inline void sample_fifo_push(int16_t sample) {
    uint16_t head = fifo.head;
    uint16_t next = (uint16_t)((head + 1u) & SAMPLE_FIFO_MASK);
    if (next == fifo.tail) {
        ++fifo.overrun;
        return;
    }
    fifo.data[head] = sample;
    fifo.head = next;
}

static inline int16_t sample_fifo_pop(void) {
    uint16_t tail = fifo.tail;
    if (tail == fifo.head) {
        ++fifo.underrun;
        return fifo.last_sample;
    }

    int16_t sample = fifo.data[tail];
    fifo.tail = (uint16_t)((tail + 1u) & SAMPLE_FIFO_MASK);
    fifo.last_sample = sample;
    return sample;
}

// Bit 0: 1 kHz tone, bit 1: 4 kHz tone (PMD 85 PC0/PC1); bit 3: the
// speaker level itself (Mato's PC1 buzzer, square waves made by software).
#define PMD85_SOUND_BITS 0x0bu

static inline int16_t pmd85_mix_sample(uint8_t bits) {
    int32_t mix = 0;
    if (bits & 8u) mix += PMD85_BEEPER_MIX_HIGH;
    if (bits & 1u)
        mix += (psg.pmd85_phase_1k & 0x80000000u)
             ? PMD85_BEEPER_MIX_HIGH
             : -PMD85_BEEPER_MIX_HIGH;
    if (bits & 2u)
        mix += (psg.pmd85_phase_4k & 0x80000000u)
             ? PMD85_BEEPER_MIX_HIGH
             : -PMD85_BEEPER_MIX_HIGH;
    return (int16_t)mix;
}

static inline void pmd85_apply_pending_bits(void) {
    if (!psg.pmd85_bits_dirty) return;
    psg.pmd85_bits = psg.pmd85_pending_bits & PMD85_SOUND_BITS;
    psg.pmd85_bits_dirty = 0;
}

// Input clock of the chip; machines with another crystal set it at boot.
static uint32_t psg_clock_hz = SN76489_CLOCK_HZ;

static inline uint64_t tone_step_q32_from_period(uint16_t period) {
    if (!period) period = 0x0400u;
    // Výstupní frekvence tónu je clock / (32 * period).
    uint64_t numerator = ((uint64_t)psg_clock_hz << 32);
    uint64_t denominator = (uint64_t)32u * period * SN76489_SAMPLE_HZ;
    return numerator / denominator;
}

static inline uint32_t tone_step_from_period(uint16_t period) {
    uint64_t step = tone_step_q32_from_period(period);
    return (step >= 0x80000000ull) ? 0u : (uint32_t)step;
}

static inline uint64_t noise_step_from_ctrl(uint8_t ctrl) {
    uint8_t rate = ctrl & 3u;
    if (rate == 3u) {
        uint16_t period = psg.tone_period[2];
        return tone_step_q32_from_period(period);
    }

    // Pevné šumové frekvence: clock/512, /1024, /2048.
    uint32_t divider = 512u << rate;
    uint64_t numerator = ((uint64_t)psg_clock_hz << 32);
    uint64_t denominator = (uint64_t)divider * SN76489_SAMPLE_HZ;
    return numerator / denominator;
}

static inline void refresh_steps(void) {
    for (int ch = 0; ch < 3; ++ch) {
        uint16_t period = psg.tone_period[ch] & 0x03FFu;
        if (period != psg.cached_period[ch]) {
            psg.cached_period[ch] = period;
            psg.tone_step[ch] = tone_step_from_period(period);
            if (ch == 2 && ((psg.noise_ctrl & 3u) == 3u))
                psg.noise_step = noise_step_from_ctrl(psg.noise_ctrl);
        }
    }

    uint8_t noise = psg.noise_ctrl & 7u;
    if (noise != psg.cached_noise_ctrl) {
        psg.cached_noise_ctrl = noise;
        psg.noise_step = noise_step_from_ctrl(noise);
        psg.lfsr = 0x10000u;
        psg.noise_out = 1;
    }
}

static inline void clock_noise_lfsr(void) {
    // TI SN76489A LFSR: feedback 0x10000, taps 0x04/0x08.
    uint32_t tap1 = (psg.lfsr & 0x04u) != 0u;
    uint32_t tap2 = ((psg.noise_ctrl & 0x04u) != 0u) &&
                    ((psg.lfsr & 0x08u) != 0u);
    uint32_t feedback = tap1 ^ tap2;
    psg.lfsr >>= 1;
    if (feedback) psg.lfsr |= 0x10000u;
    psg.noise_out = (uint8_t)(psg.lfsr & 1u);
}

// One tone channel's contribution to a sample. step == 0 means the tone is
// above Nyquist (period <= 8 at 4 MHz): the real output is then ultrasonic
// and the analog path averages it to the "high" level, which is what
// volume-register sample playback (period 0/1 tricks) relies on. Otherwise
// the square wave is box-filtered over the sample: step < 1/2 cycle, so at
// most one edge falls inside it, and the sample is the time-weighted mean
// of both levels. This removes most aliasing of the high notes.
static inline int32_t tone_sample(int ch, int32_t amp) {
    uint32_t step = psg.tone_step[ch];
    if (!step) return amp;
    uint32_t old_phase = psg.tone_phase[ch];
    uint32_t phase = old_phase + step;
    psg.tone_phase[ch] = phase;
    bool high = (phase & 0x80000000u) != 0;
    if (((old_phase ^ phase) & 0x80000000u) == 0u) return high ? amp : -amp;
    // Edge inside the sample: fraction after it = (phase past the edge) /
    // step, both scaled to 16 bits so the product fits 32-bit division.
    uint32_t after = (phase & 0x7FFFFFFFu) >> 16;
    uint32_t span = step >> 16;
    if (!span) span = 1u;
    if (after > span) after = span;
    int32_t v = (int32_t)((after * 2u * (uint32_t)amp) / span) - amp;
    return high ? v : -v;
}

static bool audio_timer_cb(repeating_timer_t *rt) {
    (void)rt;
    psg_lock_enter();

    if (psg.audio_suspended) {
        pwm_set_tracked_level(pwm_silence_level());
        psg_lock_exit();
        return true;
    }

    refresh_steps();
    int16_t machine_mix = sample_fifo_pop();

    if (!audio_audible() && psg.ondra_tone == 0 && machine_mix == 0 &&
        !psg.tape_monitor_active && !ay8910_audible()) {
        pwm_ramp_toward_silence();
        psg_lock_exit();
        return true;
    }

    int32_t mix = 0;
    for (int ch = 0; ch < 3; ++ch)
        mix += tone_sample(ch, volume_table[psg.volume[ch] & 15u]);

    int32_t noise_amp = volume_table[psg.volume[3] & 15u];
    mix += psg.noise_out ? noise_amp : -noise_amp;

    psg.noise_phase += psg.noise_step;
    while (psg.noise_phase >= 0x100000000ull) {
        psg.noise_phase -= 0x100000000ull;
        clock_noise_lfsr();
    }

    if (psg.tape_monitor_active)
        mix += psg.tape_monitor_level ? 192 : -192;
    mix += machine_mix;
    // AY-3-8910 (MSX1). Běží vždy jen jeden stroj, takže se s SN76489
    // nikdy nesčítají a rozpočet ±4096 platí dál.
    mix += ay8910_mix();

    // Maximální teoretický mix je ±4096. Převedeme jej na 8bitové PWM
    // kolem středu 128 a přidáme softwarovou master hlasitost.
    mix = (mix * (int32_t)psg.master_volume) >> 8;
    int32_t sample = 128 + (mix >> 5);
    if (sample < 0) sample = 0;
    if (sample > 255) sample = 255;
    pwm_set_tracked_level(pwm_drive_level((uint16_t)sample));
    psg_lock_exit();
    return true;
}

void sn76489_reset(void) {
#if PICOM8_AUDIO_BATCH
    reset_audio_batches();
#endif
    psg_lock_enter();
    bool was_suspended = psg.audio_suspended;
    uint32_t old_ondra_phase = psg.ondra_phase;

    psg.tone_period[0] = 0;
    psg.tone_period[1] = 0;
    psg.tone_period[2] = 0;
    psg.volume[0] = 15;
    psg.volume[1] = 15;
    psg.volume[2] = 15;
    psg.volume[3] = 15;
    psg.noise_ctrl = 0;
    psg.latched_reg = 0;
    psg.write_count = 0;
    psg.last_write = -1;

    memset(psg.tone_phase, 0, sizeof(psg.tone_phase));
    memset(psg.tone_step, 0, sizeof(psg.tone_step));
    for (int i = 0; i < 3; ++i) psg.cached_period[i] = 0xFFFFu;
    psg.noise_phase = 0;
    psg.noise_step = 0;
    psg.cached_noise_ctrl = 0xFFu;
    psg.lfsr = 0x10000u;
    psg.noise_out = 1;
    psg.ondra_tone = 0;
    psg.ondra_burst_t = ONDRA_BURST_TSTATES;
    psg.ondra_cassette = 0;
    psg.tape_monitor_active = 0;
    psg.tape_monitor_level = 0;
    psg.cassette_phase_tstates = 0;
    psg.ondra_mix_accum = 0;
    sample_fifo_clear();
    psg.ondra_phase = psg.audio_started ? old_ondra_phase : 0;
    if (!psg.master_volume) psg.master_volume = 160;
    psg.audio_suspended = was_suspended;
    if (was_suspended) psg.suspend_valid = false;
    if (psg.audio_started)
        pwm_set_tracked_level(pwm_silence_level());
    psg_lock_exit();
}

void sn76489_write(uint8_t value) {
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    ++psg.write_count;
    psg.last_write = value;

    if (value & 0x80u) {
        uint8_t reg = (value >> 4) & 7u;
        psg.latched_reg = reg;

        if ((reg & 1u) == 0u) {
            if (reg == 6u) {
                psg.noise_ctrl = value & 7u;
                // The chip clears its LFSR on every noise-register write, even
                // one repeating the current mode; force refresh_steps() to do it.
                psg.cached_noise_ctrl = 0xFFu;
            } else {
                int ch = reg >> 1;
                uint16_t old = psg.tone_period[ch];
                psg.tone_period[ch] = (uint16_t)((old & 0x03F0u) | (value & 0x0Fu));
            }
        } else {
            psg.volume[reg >> 1] = value & 0x0Fu;
        }
        psg_lock_exit();
        return;
    }

    uint8_t reg = psg.latched_reg & 7u;
    if ((reg & 1u) == 0u && reg != 6u) {
        int ch = reg >> 1;
        uint16_t old = psg.tone_period[ch];
        psg.tone_period[ch] = (uint16_t)((old & 0x000Fu) | ((uint16_t)(value & 0x3Fu) << 4));
    } else if (reg & 1u) {
        psg.volume[reg >> 1] = value & 0x0Fu;
    } else {
        // Data byte while the noise register is latched: like the volume
        // registers it takes the low bits, and restarts the LFSR (MAME).
        psg.noise_ctrl = value & 7u;
        psg.cached_noise_ctrl = 0xFFu;
    }
    psg_lock_exit();
}

void sn76489_set_clock(uint32_t clock_hz) {
    psg_lock_enter();
    psg_clock_hz = clock_hz ? clock_hz : SN76489_CLOCK_HZ;
    // Recompute every step from the new clock on the next sample.
    for (int i = 0; i < 3; ++i) psg.cached_period[i] = 0xFFFFu;
    psg.cached_noise_ctrl = 0xFFu;
    psg_lock_exit();
}

void sn76489_set_master_volume(uint8_t volume) {
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    psg.master_volume = volume;
    psg_lock_exit();
}

void sn76489_set_ondra_sources(uint8_t tone, uint8_t cassette_level) {
#if PICOM8_AUDIO_BATCH
    // Earlier instructions were clocked with the previous tone and level.
    sn76489_cassette_flush();
#endif
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    tone &= 7u;
    // A latch edge restarts the multivibrator; back to 0 ends it at once.
    if (tone != psg.ondra_tone)
        psg.ondra_burst_t = tone ? 0u : (uint16_t)ONDRA_BURST_TSTATES;
    psg.ondra_tone = tone;
    psg.ondra_cassette = cassette_level ? 1u : 0u;
    psg_lock_exit();
}

void sn76489_tape_monitor_set(uint8_t active, uint8_t level) {
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    psg.tape_monitor_active = active ? 1u : 0u;
    psg.tape_monitor_level = level ? 1u : 0u;
    psg_lock_exit();
}

void sn76489_cassette_reset(uint8_t cassette_level) {
#if PICOM8_AUDIO_BATCH
    sn76489_cassette_batch.pending = 0;
    sn76489_cassette_batch.active = cassette_level ? 1u : 0u;
#endif
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    psg.ondra_cassette = cassette_level ? 1u : 0u;
    psg.cassette_phase_tstates = 0;
    psg.ondra_mix_accum = 0;
    sample_fifo_clear();
    psg_lock_exit();
}

void PICOM8_HOT_FUNC(sn76489_cassette_advance)(uint8_t cassette_level, uint32_t tstates) {
    psg_lock_enter();
    if (psg.audio_suspended) {
        psg.suspend_valid = false;
        psg_lock_exit();
        return;
    }

    uint8_t level = cassette_level ? 1u : 0u;

    // Z80 I/O callback zatim nerika presny T-state uvnitr instrukce.
    // Vzorky vestaveneho zvuku se proto skladaji po instrukcnich usecich;
    // batched callers pass several instructions with an unchanged level and
    // tone, so the tone square wave is integrated exactly across its edges.
    while (tstates) {
        uint32_t room = ONDRA_CASSETTE_TSTATES_PER_SAMPLE -
                        psg.cassette_phase_tstates;
        uint32_t chunk = (tstates < room) ? tstates : room;
        uint8_t tone = psg.ondra_tone & 7u;

        if (level)
            psg.ondra_mix_accum +=
                (int32_t)ONDRA_CASSETTE_MIX_HIGH * (int32_t)chunk;
        if (tone) {
            uint32_t step = ondra_tone_step_per_tstate(tone);
            uint32_t left = chunk - ondra_burst_run(chunk);
            while (left) {
                uint32_t phase = psg.ondra_phase;
                // T-states until the sign bit flips; chunk <= 64 keeps
                // step * left far below 2^32.
                uint32_t distance = 0x80000000u - (phase & 0x7FFFFFFFu);
                uint32_t part = left;
                if (step * left > distance)
                    part = (distance + step - 1u) / step;
                psg.ondra_mix_accum +=
                    ((phase & 0x80000000u) != 0u
                        ? ONDRA_TONE_MIX_HIGH
                        : -ONDRA_TONE_MIX_HIGH) * (int32_t)part;
                psg.ondra_phase = phase + step * part;
                left -= part;
            }
        }
        psg.cassette_phase_tstates =
            (uint8_t)(psg.cassette_phase_tstates + chunk);
        tstates -= chunk;

        if (psg.cassette_phase_tstates ==
            ONDRA_CASSETTE_TSTATES_PER_SAMPLE) {
            sample_fifo_push(ondra_mix_from_accum(psg.ondra_mix_accum));
            psg.cassette_phase_tstates = 0;
            psg.ondra_mix_accum = 0;
        }
    }
    psg.ondra_cassette = level;
    psg_lock_exit();
}

void sn76489_pmd85_reset(void) {
#if PICOM8_AUDIO_BATCH
    reset_audio_batches();
#endif
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    psg.pmd85_bits = 0;
    psg.pmd85_pending_bits = 0;
    psg.pmd85_bits_dirty = 0;
    psg.pmd85_phase_1k = 0;
    psg.pmd85_phase_4k = 0;
    psg.pmd85_sample_accum = 0;
    psg.pmd85_sample_cycles_left =
        (PMD85_BEEPER_CPU_HZ - 1u) / SN76489_SAMPLE_HZ + 1u;
    sample_fifo_clear();
    if (!psg.master_volume) psg.master_volume = 160;
    if (psg.audio_started)
        pwm_set_tracked_level(pwm_silence_level());
    psg_lock_exit();
}

void sn76489_pmd85_set_bits(uint8_t bits) {
    psg_lock_enter();
    if (psg.audio_suspended) psg.suspend_valid = false;
    psg.pmd85_pending_bits = bits & PMD85_SOUND_BITS;
    psg.pmd85_bits_dirty = psg.pmd85_pending_bits != psg.pmd85_bits;
#if PICOM8_AUDIO_BATCH
    // After the writing instruction, flush all earlier/current cycles with
    // the old pins before applying this new level, exactly as unbatched timing.
    sn76489_pmd85_batch.edge = psg.pmd85_bits_dirty;
#endif
    psg_lock_exit();
}

void PICOM8_HOT_FUNC(sn76489_pmd85_advance)(uint32_t tstates) {
#if PICOM8_AUDIO_BATCH
    sn76489_pmd85_batch.edge = 0;
#endif
    psg_lock_enter();
    if (psg.audio_suspended) {
        psg.suspend_valid = false;
        psg_lock_exit();
        return;
    }

    while (tstates) {
        uint32_t room = psg.pmd85_sample_cycles_left;
        uint32_t chunk = (tstates < room) ? tstates : room;
        uint8_t bits = psg.pmd85_bits & PMD85_SOUND_BITS;

        psg.pmd85_phase_1k +=
            (uint32_t)((uint64_t)PMD85_BEEPER_1K_STEP * chunk);
        psg.pmd85_phase_4k +=
            (uint32_t)((uint64_t)PMD85_BEEPER_4K_STEP * chunk);
        psg.pmd85_sample_accum += chunk * SN76489_SAMPLE_HZ;
        psg.pmd85_sample_cycles_left -= chunk;
        tstates -= chunk;

        if (psg.pmd85_sample_accum >= PMD85_BEEPER_CPU_HZ) {
            psg.pmd85_sample_accum -= PMD85_BEEPER_CPU_HZ;
            // Carry the fractional sample interval instead of dividing after
            // every CPU instruction. The remainder is less than one sample.
            psg.pmd85_sample_cycles_left = PMD85_BEEPER_CPU_HZ / SN76489_SAMPLE_HZ +
                (psg.pmd85_sample_accum < PMD85_BEEPER_CPU_HZ % SN76489_SAMPLE_HZ);
            sample_fifo_push(pmd85_mix_sample(bits));
        }
    }

    pmd85_apply_pending_bits();
    psg_lock_exit();
}

static uint32_t beeper_cpu_hz, beeper_step, beeper_phase, beeper_accum;
static uint32_t beeper_sample_period, beeper_sample_remainder, beeper_sample_cycles_left;

void sn76489_beeper_reset(uint32_t cpu_hz, uint32_t tone_hz) {
    sn76489_pmd85_reset();
    beeper_cpu_hz = cpu_hz ? cpu_hz : 2000000u;
    beeper_step = (uint32_t)(((uint64_t)tone_hz << 32) / beeper_cpu_hz);
    beeper_phase = beeper_accum = 0;
    beeper_sample_period = beeper_cpu_hz / SN76489_SAMPLE_HZ;
    beeper_sample_remainder = beeper_cpu_hz % SN76489_SAMPLE_HZ;
    beeper_sample_cycles_left = beeper_sample_period + (beeper_sample_remainder != 0);
}

void sn76489_beeper_set_tone(uint32_t tone_hz) {
#if PICOM8_AUDIO_BATCH
    sn76489_beeper_flush();     // earlier cycles keep the previous pitch
#endif
    if (beeper_cpu_hz)
        beeper_step = (uint32_t)(((uint64_t)tone_hz << 32) / beeper_cpu_hz);
}

void PICOM8_HOT_FUNC(sn76489_beeper_advance)(uint8_t active, uint32_t tstates) {
    psg_lock_enter();
    if (!psg.audio_suspended && beeper_cpu_hz) {
        while (tstates) {
            uint32_t room = beeper_sample_cycles_left;
            uint32_t chunk = tstates < room ? tstates : room;
            beeper_phase += beeper_step * chunk;
            beeper_accum += chunk * SN76489_SAMPLE_HZ;
            beeper_sample_cycles_left -= chunk;
            tstates -= chunk;
            if (beeper_accum >= beeper_cpu_hz) {
                beeper_accum -= beeper_cpu_hz;
                beeper_sample_cycles_left = beeper_sample_period +
                    (beeper_accum < beeper_sample_remainder);
                sample_fifo_push(active ? ((beeper_phase & 0x80000000u) ? 1400 : -1400) : 0);
            }
        }
    }
    psg_lock_exit();
}

void sn76489_audio_init(unsigned int gpio_pin) {
    if (psg.audio_started) return;
    if (!psg_lock_ready) {
        critical_section_init(&psg_lock);
        psg_lock_ready = true;
    }

    sn76489_reset();
    ay8910_init(AY8910_MSX_CLOCK_HZ, SN76489_SAMPLE_HZ);
    gpio_set_function(gpio_pin, GPIO_FUNC_PWM);
    psg.pwm_slice = pwm_gpio_to_slice_num(gpio_pin);
    psg.pwm_channel = pwm_gpio_to_channel(gpio_pin);

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_wrap(&cfg, 255);
    pwm_config_set_clkdiv(&cfg, 1.0f); // carrier je sysclk / 256
    pwm_init(psg.pwm_slice, &cfg, true);
    pwm_set_tracked_level(pwm_silence_level());

    // Záporná perioda omezuje drift: callback je plánovaný vůči
    // předchozímu termínu, ne vůči okamžiku dokončení callbacku.
    add_repeating_timer_us(-(1000000 / (int)SN76489_SAMPLE_HZ),
                           audio_timer_cb, NULL, &psg.timer);
    psg.audio_started = true;
}

#if PICOM8_AUDIO_BATCH
void PICOM8_HOT_FUNC(sn76489_pmd85_flush)(void) {
    uint32_t pending = sn76489_pmd85_batch.pending;
    if (!pending && !sn76489_pmd85_batch.edge) return;
    sn76489_pmd85_batch.pending = 0;
    sn76489_pmd85_advance(pending);
}

void PICOM8_HOT_FUNC(sn76489_beeper_flush)(void) {
    uint32_t pending = sn76489_beeper_batch.pending;
    if (!pending) return;
    sn76489_beeper_batch.pending = 0;
    sn76489_beeper_advance(sn76489_beeper_batch.active, pending);
}

void PICOM8_HOT_FUNC(sn76489_cassette_flush)(void) {
    uint32_t pending = sn76489_cassette_batch.pending;
    if (!pending) return;
    sn76489_cassette_batch.pending = 0;
    sn76489_cassette_advance(sn76489_cassette_batch.active, pending);
}

void sn76489_audio_flush(void) {
    sn76489_pmd85_flush();
    sn76489_beeper_flush();
    sn76489_cassette_flush();
}
#endif

void sn76489_get_snapshot(sn76489_snapshot_t *state) {
    psg_lock_enter();
    const sn76489_state_t *s = psg.audio_suspended && psg.suspend_valid
                              ? &psg_suspended : &psg;
    for (int k = 0; k < 3; ++k) {
        state->registers[k * 2] = s->tone_period[k] & 1023u;
        state->registers[k * 2 + 1] = s->volume[k] & 15u;
        state->tone_phases[k] = s->tone_phase[k] + 0x80000000u;
    }
    state->registers[6] = s->noise_ctrl & 7u;
    state->registers[7] = s->volume[3] & 15u;
    state->latched_register = s->latched_reg & 7u;
    state->noise_shift_register = s->lfsr;
    state->noise_phase = (uint32_t)s->noise_phase;
    state->write_count = s->write_count;
    state->last_write = s->last_write;
    psg_lock_exit();
}

void sn76489_set_snapshot(const sn76489_snapshot_t *state) {
    psg_lock_enter();
    // The suspended copy belongs to the old machine state. Resume must use
    // these new registers while retaining the real PWM/timer configuration.
    psg.suspend_valid = false;
    for (int k = 0; k < 3; ++k) {
        psg.tone_period[k] = state->registers[k * 2] & 1023u;
        psg.volume[k] = state->registers[k * 2 + 1] & 15u;
        psg.cached_period[k] = 0xFFFFu;
    }
    psg.noise_ctrl = state->registers[6] & 7u;
    psg.volume[3] = state->registers[7] & 15u;
    psg.cached_noise_ctrl = 0xFFu;
    refresh_steps();
    for (int k = 0; k < 3; ++k) {
        psg.tone_phase[k] = state->tone_phases[k] + 0x80000000u;
    }
    psg.noise_phase = state->noise_phase;
    psg.lfsr = state->noise_shift_register & 0x1FFFFu;
    psg.noise_out = psg.lfsr & 1u;
    psg.latched_reg = state->latched_register & 7u;
    psg.write_count = state->write_count;
    psg.last_write = state->last_write;
    sample_fifo_clear();
    psg_lock_exit();
}

void sn76489_audio_suspend(void) {
#if PICOM8_AUDIO_BATCH
    sn76489_audio_flush();
#endif
    psg_lock_enter();
    if (!psg.audio_started || psg.audio_suspended) {
        psg_lock_exit();
        return;
    }

    psg_suspended = psg;
    psg.audio_suspended = true;
    psg.suspend_valid = true;
    sample_fifo_clear();
    pwm_set_tracked_level(pwm_silence_level());
    psg_lock_exit();
}

void sn76489_audio_resume(void) {
    psg_lock_enter();
    if (!psg.audio_suspended) {
        psg_lock_exit();
        return;
    }

    if (psg.suspend_valid) {
        uint pwm_slice = psg.pwm_slice;
        uint pwm_channel = psg.pwm_channel;
        repeating_timer_t timer = psg.timer;
        bool audio_started = psg.audio_started;

        psg = psg_suspended;
        psg.pwm_slice = pwm_slice;
        psg.pwm_channel = pwm_channel;
        psg.timer = timer;
        psg.audio_started = audio_started;
        psg.pwm_level = pwm_silence_level();
    }

    // Vzorky z doby před menu už nejsou aktuální; hraje se od čistého FIFO.
    sample_fifo_clear();
    psg.audio_suspended = false;
    psg.suspend_valid = false;
    pwm_set_tracked_level(pwm_silence_level());
    psg_lock_exit();
}
