// =====================================================================
// retro_audio.c — SN76489 a vestavěný zvuk strojů pro libretro.
// ---------------------------------------------------------------------
// Implementuje stejné rozhraní devices/sn76489.h jako firmware picoM8,
// takže sběrnice strojů zůstávají beze změny. Syntéza (tónové kanály,
// LFSR šumu, mix Ondry a beeper PMD 85) je převzatá 1:1 z firmwaru;
// jiný je jen „pohon“:
//
//   firmware: timer IRQ 31 250 Hz tahá vzorky stroje z FIFO a míchá PSG
//   libretro: v okamžiku, kdy stroj dokončí vzorek, se rovnou přimíchá
//             PSG a výsledek jde do výstupního bufferu
//
// Zvuk je tak přesně svázaný s emulovaným časem a nemá žádné FIFO,
// které by mohlo podtéct nebo přetéct.
//
// Na desce picoM8 odděluje stejnosměrnou složku kondenzátor na výstupu.
// Tady jeho roli hraje jednopólová horní propust (DC blocker), jinak by
// klidová úroveň kazetového výstupu Ondry posouvala celý signál.
// =====================================================================
#include "sn76489.h"
#include "retro_audio.h"

#include <stdbool.h>
#include <string.h>

#define ONDRA_CASSETTE_CPU_HZ 2000000u
#define ONDRA_CASSETTE_TSTATES_PER_SAMPLE \
    (ONDRA_CASSETTE_CPU_HZ / SN76489_SAMPLE_HZ)
#define ONDRA_CASSETTE_MIX_HIGH 384u
#define ONDRA_TONE_MIX_HIGH 384

#define PMD85_BEEPER_CPU_HZ 2048000u
#define PMD85_BEEPER_MIX_HIGH 512
#define PMD85_BEEPER_1K_STEP \
    ((uint32_t)(((uint64_t)1000u << 32) / PMD85_BEEPER_CPU_HZ))
#define PMD85_BEEPER_4K_STEP \
    ((uint32_t)(((uint64_t)4000u << 32) / PMD85_BEEPER_CPU_HZ))

#if ONDRA_CASSETTE_TSTATES_PER_SAMPLE != 64u
#error "Ondra cassette timing expects 64 T-states per audio sample"
#endif

// Výstupní buffer: jeden snímek Ondry je 624 vzorků; rezerva pokryje
// i delší snímky a pár snímků bez vyzvednutí.
#define OUT_MAX_FRAMES 4096u

#define RETRO_MASTER_VOLUME 255u

typedef struct {
    uint16_t tone_period[3];   // 10 bitů, 0 se chová jako 0x400
    uint8_t volume[4];         // 0 = maximum, 15 = ticho
    uint8_t noise_ctrl;        // bit2 white, bity1..0 frekvence
    uint8_t latched_reg;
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

    uint8_t master_volume;
    uint8_t ondra_tone;
    uint8_t ondra_cassette;
    uint8_t tape_monitor_active;
    uint8_t tape_monitor_level;
    uint8_t cassette_phase_tstates;
    int32_t ondra_mix_accum;
    uint32_t ondra_phase;
    uint8_t pmd85_bits;
    uint8_t pmd85_pending_bits;
    uint8_t pmd85_bits_dirty;
    uint32_t pmd85_sample_accum;
    uint32_t pmd85_phase_1k;
    uint32_t pmd85_phase_4k;
} sn76489_state_t;

static sn76489_state_t psg;

static int16_t out_buf[OUT_MAX_FRAMES * 2];
static size_t out_frames;
static int32_t dc_prev_in, dc_prev_out;

// Přibližná amplitudová tabulka po 2 dB. Poslední hodnota je ticho.
static const uint16_t volume_table[16] = {
    1024, 813, 646, 513, 407, 323, 257, 204,
    162, 129, 102, 81, 64, 51, 40, 0
};

static const uint16_t ondra_freqs[8] =
    { 0, 384, 606, 827, 1366, 1508, 1615, 1753 };

// ---------------------------------------------------------------------
// Syntéza PSG (shodná s firmwarem)
// ---------------------------------------------------------------------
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
    if (rate == 3u) return tone_step_q32_from_period(psg.tone_period[2]);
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

// Jeden výstupní vzorek: PSG + vestavěný zvuk stroje. Odpovídá tělu
// audio_timer_cb() ve firmwaru, jen místo PWM jde vzorek do bufferu.
static void emit_sample(int16_t machine_mix) {
    refresh_steps();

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

    // Teoretický rozsah mixu je ±4096. Firmware ho po hlasitosti posune
    // na 8bitové PWM; tady na 16 bitů: ±4096 × 255 / 32 ≈ ±32 640.
    // Výchozí hlasitost je proto plná (255), ne 160 jako na desce, kde
    // signál ještě zesiluje analogová cesta — jinak by vestavěný tón
    // Ondry (±384) hrál na handheldu sotva slyšitelně.
    mix = (mix * (int32_t)psg.master_volume) >> 5;

    // DC blocker: y[n] = x[n] − x[n−1] + R·y[n−1], R = 0,995.
    int32_t y = mix - dc_prev_in + ((dc_prev_out * 32604) >> 15);
    dc_prev_in = mix;
    dc_prev_out = y;

    if (y > 32767) y = 32767;
    if (y < -32768) y = -32768;

    if (out_frames < OUT_MAX_FRAMES) {
        out_buf[out_frames * 2] = (int16_t)y;
        out_buf[out_frames * 2 + 1] = (int16_t)y;
        ++out_frames;
    }
}

void retro_audio_take(const int16_t **data, size_t *frames) {
    *data = out_buf;
    *frames = out_frames;
    out_frames = 0;
}

// CPU T-states of the current frame already turned into samples, and the
// leftover fraction of a sample (in T-states x SN76489_SAMPLE_HZ).
static uint32_t psg_sync_pos;
static uint64_t psg_sync_accum;

void retro_audio_discard(void) {
    out_frames = 0;
    psg_sync_pos = 0;
}

void retro_audio_psg_sync(uint32_t frame_tstates, uint32_t cpu_hz) {
    if (!cpu_hz || frame_tstates <= psg_sync_pos) return;
    psg_sync_accum += (uint64_t)(frame_tstates - psg_sync_pos) *
                      SN76489_SAMPLE_HZ;
    psg_sync_pos = frame_tstates;
    while (psg_sync_accum >= cpu_hz) {
        psg_sync_accum -= cpu_hz;
        emit_sample(0);
    }
}

void retro_audio_psg_frame_end(uint32_t frame_tstates, uint32_t cpu_hz) {
    retro_audio_psg_sync(frame_tstates, cpu_hz);
    psg_sync_pos = 0;
}

// ---------------------------------------------------------------------
// Rozhraní sn76489.h
// ---------------------------------------------------------------------
static inline int16_t ondra_mix_from_accum(int32_t accum) {
    if (accum >= 0)
        return (int16_t)((accum + (ONDRA_CASSETTE_TSTATES_PER_SAMPLE / 2u)) /
                         ONDRA_CASSETTE_TSTATES_PER_SAMPLE);
    return (int16_t)-(((-accum) + (ONDRA_CASSETTE_TSTATES_PER_SAMPLE / 2u)) /
                      ONDRA_CASSETTE_TSTATES_PER_SAMPLE);
}

static inline uint32_t ondra_tone_step_per_tstate(uint8_t tone) {
    return (uint32_t)(((uint64_t)ondra_freqs[tone & 7u] << 32) /
                      ONDRA_CASSETTE_CPU_HZ);
}

static inline int16_t pmd85_mix_sample(uint8_t bits) {
    int32_t mix = 0;
    if (bits & 1u)
        mix += (psg.pmd85_phase_1k & 0x80000000u)
             ? PMD85_BEEPER_MIX_HIGH : -PMD85_BEEPER_MIX_HIGH;
    if (bits & 2u)
        mix += (psg.pmd85_phase_4k & 0x80000000u)
             ? PMD85_BEEPER_MIX_HIGH : -PMD85_BEEPER_MIX_HIGH;
    return (int16_t)mix;
}

void sn76489_reset(void) {
    uint32_t old_ondra_phase = psg.ondra_phase;
    uint8_t master = psg.master_volume;

    memset(&psg, 0, sizeof psg);
    for (int i = 0; i < 4; ++i) psg.volume[i] = 15;
    psg.last_write = -1;
    for (int i = 0; i < 3; ++i) psg.cached_period[i] = 0xFFFFu;
    psg.cached_noise_ctrl = 0xFFu;
    psg.lfsr = 0x10000u;
    psg.noise_out = 1;
    psg.ondra_phase = old_ondra_phase;
    psg.master_volume = master ? master : RETRO_MASTER_VOLUME;
}

void sn76489_write(uint8_t value) {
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
                psg.tone_period[ch] =
                    (uint16_t)((old & 0x03F0u) | (value & 0x0Fu));
            }
        } else {
            psg.volume[reg >> 1] = value & 0x0Fu;
        }
        return;
    }

    uint8_t reg = psg.latched_reg & 7u;
    if ((reg & 1u) == 0u && reg != 6u) {
        int ch = reg >> 1;
        uint16_t old = psg.tone_period[ch];
        psg.tone_period[ch] =
            (uint16_t)((old & 0x000Fu) | ((uint16_t)(value & 0x3Fu) << 4));
    } else if (reg & 1u) {
        psg.volume[reg >> 1] = value & 0x0Fu;
    } else {
        // Data byte while the noise register is latched: like the volume
        // registers it takes the low bits, and restarts the LFSR (MAME).
        psg.noise_ctrl = value & 7u;
        psg.cached_noise_ctrl = 0xFFu;
    }
}

void sn76489_set_clock(uint32_t clock_hz) {
    psg_clock_hz = clock_hz ? clock_hz : SN76489_CLOCK_HZ;
    // Recompute every step from the new clock on the next sample.
    for (int i = 0; i < 3; ++i) psg.cached_period[i] = 0xFFFFu;
    psg.cached_noise_ctrl = 0xFFu;
}

void sn76489_set_master_volume(uint8_t volume) { psg.master_volume = volume; }

void sn76489_set_ondra_sources(uint8_t tone, uint8_t cassette_level) {
    psg.ondra_tone = tone & 7u;
    psg.ondra_cassette = cassette_level ? 1u : 0u;
}

void sn76489_tape_monitor_set(uint8_t active, uint8_t level) {
    psg.tape_monitor_active = active ? 1u : 0u;
    psg.tape_monitor_level = level ? 1u : 0u;
}

void sn76489_cassette_reset(uint8_t cassette_level) {
    psg.ondra_cassette = cassette_level ? 1u : 0u;
    psg.cassette_phase_tstates = 0;
    psg.ondra_mix_accum = 0;
}

void sn76489_cassette_advance(uint8_t cassette_level, uint32_t tstates) {
    uint8_t level = cassette_level ? 1u : 0u;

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
            psg.ondra_mix_accum +=
                ((psg.ondra_phase & 0x80000000u) != 0u
                    ? ONDRA_TONE_MIX_HIGH
                    : -ONDRA_TONE_MIX_HIGH) * (int32_t)chunk;
            psg.ondra_phase += (uint32_t)((uint64_t)step * chunk);
        }
        psg.cassette_phase_tstates =
            (uint8_t)(psg.cassette_phase_tstates + chunk);
        tstates -= chunk;

        if (psg.cassette_phase_tstates == ONDRA_CASSETTE_TSTATES_PER_SAMPLE) {
            emit_sample(ondra_mix_from_accum(psg.ondra_mix_accum));
            psg.cassette_phase_tstates = 0;
            psg.ondra_mix_accum = 0;
        }
    }
    psg.ondra_cassette = level;
}

void sn76489_pmd85_reset(void) {
    psg.pmd85_bits = 0;
    psg.pmd85_pending_bits = 0;
    psg.pmd85_bits_dirty = 0;
    psg.pmd85_phase_1k = 0;
    psg.pmd85_phase_4k = 0;
    psg.pmd85_sample_accum = 0;
    if (!psg.master_volume) psg.master_volume = RETRO_MASTER_VOLUME;
}

void sn76489_pmd85_set_bits(uint8_t bits) {
    psg.pmd85_pending_bits = bits & 3u;
    psg.pmd85_bits_dirty = psg.pmd85_pending_bits != psg.pmd85_bits;
}

void sn76489_pmd85_advance(uint32_t tstates) {
    while (tstates) {
        uint32_t room =
            ((PMD85_BEEPER_CPU_HZ - 1u - psg.pmd85_sample_accum) /
             SN76489_SAMPLE_HZ) + 1u;
        uint32_t chunk = (tstates < room) ? tstates : room;
        uint8_t bits = psg.pmd85_bits & 3u;

        psg.pmd85_phase_1k +=
            (uint32_t)((uint64_t)PMD85_BEEPER_1K_STEP * chunk);
        psg.pmd85_phase_4k +=
            (uint32_t)((uint64_t)PMD85_BEEPER_4K_STEP * chunk);
        psg.pmd85_sample_accum += chunk * SN76489_SAMPLE_HZ;
        tstates -= chunk;

        if (psg.pmd85_sample_accum >= PMD85_BEEPER_CPU_HZ) {
            psg.pmd85_sample_accum -= PMD85_BEEPER_CPU_HZ;
            emit_sample(pmd85_mix_sample(bits));
        }
    }

    if (psg.pmd85_bits_dirty) {
        psg.pmd85_bits = psg.pmd85_pending_bits & 3u;
        psg.pmd85_bits_dirty = 0;
    }
}

// Na desce: PWM výstup a timer IRQ. Tady se nic spouštět nemusí.
void sn76489_audio_init(unsigned int gpio_pin) {
    (void)gpio_pin;
    sn76489_reset();
}
void sn76489_audio_suspend(void) {}
void sn76489_audio_resume(void) {}

void sn76489_get_snapshot(sn76489_snapshot_t *state) {
    for (int k = 0; k < 3; ++k) {
        state->registers[k * 2] = psg.tone_period[k] & 1023u;
        state->registers[k * 2 + 1] = psg.volume[k] & 15u;
        state->tone_phases[k] = psg.tone_phase[k] + 0x80000000u;
    }
    state->registers[6] = psg.noise_ctrl & 7u;
    state->registers[7] = psg.volume[3] & 15u;
    state->latched_register = psg.latched_reg & 7u;
    state->noise_shift_register = psg.lfsr;
    state->noise_phase = (uint32_t)psg.noise_phase;
    state->write_count = psg.write_count;
    state->last_write = psg.last_write;
}

void sn76489_set_snapshot(const sn76489_snapshot_t *state) {
    for (int k = 0; k < 3; ++k) {
        psg.tone_period[k] = state->registers[k * 2] & 1023u;
        psg.volume[k] = state->registers[k * 2 + 1] & 15u;
        psg.cached_period[k] = 0xFFFFu;
    }
    psg.noise_ctrl = state->registers[6] & 7u;
    psg.volume[3] = state->registers[7] & 15u;
    psg.cached_noise_ctrl = 0xFFu;
    refresh_steps();
    for (int k = 0; k < 3; ++k)
        psg.tone_phase[k] = state->tone_phases[k] + 0x80000000u;
    psg.noise_phase = state->noise_phase;
    psg.lfsr = state->noise_shift_register & 0x1FFFFu;
    psg.noise_out = psg.lfsr & 1u;
    psg.latched_reg = state->latched_register & 7u;
    psg.write_count = state->write_count;
    psg.last_write = state->last_write;
}
