#include "ay8910.h"

#include <stdbool.h>
#include <string.h>

#define REG_COUNT 16

static ay8910_port_a_reader_t port_a_reader;

// Registry: 0/1 perioda A, 2/3 B, 4/5 C, 6 šum, 7 mixér, 8-10 hlasitosti,
// 11/12 perioda obálky, 13 tvar obálky, 14/15 I/O brány.
enum {
    R_MIXER = 7,
    R_VOL_A = 8,
    R_ENV_SHAPE = 13,
    R_IO_A = 14,
    R_IO_B = 15,
};

// Bits each register really has. The AY-3-8910 does not store the others,
// so they read back as 0 (MSX software reads registers back, e.g. R7).
static const uint8_t reg_mask[REG_COUNT] = {
    0xff, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x1f, 0xff,
    0x1f, 0x1f, 0x1f, 0xff, 0xff, 0x0f, 0xff, 0xff
};

// Measured AY-3-8910 DAC levels (ayumi's AY table), full channel = 2048.
// The steps are uneven, 1.5 to 4 dB, not an ideal 3 dB ladder. The mixer
// divides the sum by 32 and applies master volume; three channels at full
// level give 6144, which still passes without clipping.
static const uint16_t volume_table[16] = {
    0,   20,  30,  43,  63,  93,  132, 220,
    259, 420, 598, 764, 1009, 1301, 1650, 2048
};

// Fractions of a sample are Q15: FRAC_ONE = the whole sample.
#define FRAC_ONE 32768u
// Noise and envelope rates are events per sample in Q8.24, so periods 1-3
// (several events per sample) no longer overflow.
#define RATE_SHIFT 24u
#define RATE_MASK ((1u << RATE_SHIFT) - 1u)

static struct {
    uint8_t regs[REG_COUNT];
    uint8_t addr;

    // Core 0 writes these with single 32-bit stores; Core 1 only reads.
    volatile uint32_t tone_step[3];     // Q0.32 cycles/sample, 0 = ultrasonic
    volatile uint32_t noise_step;       // Q8.24 LFSR shifts per sample
    volatile uint32_t env_step;         // Q8.24 envelope steps per sample
    // Set by an R13 write on Core 0; Core 1 restarts the envelope itself,
    // so the restart never interleaves with an envelope step.
    volatile uint8_t env_restart_pending;

    uint32_t tone_phase[3];

    uint32_t noise_acc;
    uint32_t noise_lfsr;
    uint8_t  noise_out;

    uint32_t env_acc;
    uint8_t  env_step_index;      // 0..15 v aktuálním průběhu
    uint8_t  env_level;           // 0..15 hlasitost z obálky
    uint8_t  env_attack;          // stoupá, nebo klesá
    uint8_t  env_holding;

    uint32_t clock_hz;
    uint32_t sample_hz;
} ay;

// Tón, šum i krok obálky běží na clock/(16*perioda). Obálka má v datasheetu
// frekvenci clock/(256*perioda) za celý průběh o 16 krocích, takže krok
// vychází taky na clock/(16*perioda). Perioda 0 se chová jako 1.
static uint64_t rate_per_sample(uint32_t period, unsigned frac_bits) {
    if (!period) period = 1;
    if (!ay.sample_hz) return 0;
    return ((uint64_t)ay.clock_hz << frac_bits) /
           ((uint64_t)16u * period * ay.sample_hz);
}

static uint32_t rate_q24(uint32_t period) {
    uint64_t rate = rate_per_sample(period, RATE_SHIFT);
    return rate > 0xffffffffull ? 0xffffffffu : (uint32_t)rate;
}

static void refresh_tone(int ch) {
    uint32_t period = (uint32_t)(ay.regs[ch * 2] |
                                 ((ay.regs[ch * 2 + 1] & 0x0fu) << 8));
    uint64_t step = rate_per_sample(period, 32u);
    // At or above half the sample rate (period <= 7 on MSX) the tone is
    // ultrasonic; 0 marks it so the mixer holds the output high.
    ay.tone_step[ch] = step >= 0x80000000ull ? 0u : (uint32_t)step;
}

static void refresh_noise(void) {
    ay.noise_step = rate_q24(ay.regs[6] & 0x1fu);
}

static void refresh_envelope(void) {
    ay.env_step = rate_q24((uint32_t)(ay.regs[11] | (ay.regs[12] << 8)));
}

// Tvar obálky: bit 3 continue, bit 2 attack, bit 1 alternate, bit 0 hold.
static void env_restart(void) {
    uint8_t shape = ay.regs[R_ENV_SHAPE] & 0x0fu;
    ay.env_step_index = 0;
    ay.env_holding = 0;
    ay.env_attack = (shape & 0x04u) != 0u;          // attack = stoupá
    ay.env_level = ay.env_attack ? 0u : 15u;
    ay.env_acc = 0;
}

static void env_advance(void) {
    uint8_t shape = ay.regs[R_ENV_SHAPE] & 0x0fu;
    if (ay.env_holding) return;

    if (ay.env_step_index < 15) {
        ++ay.env_step_index;
    } else {
        // Konec průběhu: buď se drží, nebo se opakuje (případně obrátí).
        if (!(shape & 0x08u)) {                     // continue = 0 -> ticho
            ay.env_level = 0;
            ay.env_holding = 1;
            return;
        }
        if (shape & 0x01u) {                        // hold
            if (shape & 0x02u)                      // alternate + hold
                ay.env_level = (uint8_t)(15u - ay.env_level);
            ay.env_holding = 1;
            return;
        }
        ay.env_step_index = 0;
        if (shape & 0x02u) ay.env_attack = !ay.env_attack;   // alternate
    }

    ay.env_level = ay.env_attack ? ay.env_step_index
                                 : (uint8_t)(15u - ay.env_step_index);
}

void ay8910_init(uint32_t clock_hz, uint32_t sample_hz) {
    ay.clock_hz = clock_hz ? clock_hz : AY8910_MSX_CLOCK_HZ;
    ay.sample_hz = sample_hz;
    ay8910_reset();
}

void ay8910_reset(void) {
    // The chip clears every register: tones and noise enabled at volume 0
    // (silent), both I/O ports inputs.
    memset(ay.regs, 0, sizeof ay.regs);
    ay.addr = 0;

    memset(ay.tone_phase, 0, sizeof ay.tone_phase);
    ay.noise_acc = 0;
    ay.noise_lfsr = 1;
    ay.noise_out = 1;
    ay.env_acc = 0;
    ay.env_step_index = 0;
    ay.env_level = 0;
    ay.env_attack = 0;
    ay.env_holding = 1;
    ay.env_restart_pending = 0;

    for (int ch = 0; ch < 3; ++ch) refresh_tone(ch);
    refresh_noise();
    refresh_envelope();
}

void ay8910_write_addr(uint8_t value) {
    ay.addr = value & 0x0fu;
}

void ay8910_write_data(uint8_t value) {
    uint8_t reg = ay.addr;
    ay.regs[reg] = value & reg_mask[reg];

    switch (reg) {
    case 0: case 1: refresh_tone(0); break;
    case 2: case 3: refresh_tone(1); break;
    case 4: case 5: refresh_tone(2); break;
    case 6: refresh_noise(); break;
    case 11: case 12: refresh_envelope(); break;
    case R_ENV_SHAPE:
        ay.env_restart_pending = 1;      // zápis tvaru obálku restartuje
        break;
    default: break;
    }
}

// Port B pins: the output latch when R7 bit 7 makes it an output,
// otherwise nothing drives them and they float high.
static uint8_t port_b_pins(void) {
    return (ay.regs[R_MIXER] & 0x80u) ? ay.regs[R_IO_B] : 0xffu;
}

uint8_t ay8910_read_data(void) {
    if (ay.addr == R_IO_A && !(ay.regs[R_MIXER] & 0x40u))
        return port_a_reader ? port_a_reader(port_b_pins()) : 0xffu;
    if (ay.addr == R_IO_B && !(ay.regs[R_MIXER] & 0x80u))
        return 0xffu;
    return ay.regs[ay.addr];
}

void ay8910_set_port_a_reader(ay8910_port_a_reader_t reader) {
    port_a_reader = reader;
}

// A channel switched off in the mixer still outputs a level that follows
// its volume (that is how MSX plays samples), so only the volume counts.
int ay8910_audible(void) {
    if (ay.env_restart_pending) return 1;
    for (int ch = 0; ch < 3; ++ch) {
        uint8_t vol = ay.regs[R_VOL_A + ch];
        if (vol & 0x10u) {               // řízeno obálkou
            if (!ay.env_holding || ay.env_level) return 1;
        } else if (vol & 0x0fu) {
            return 1;
        }
    }
    return 0;
}

// Share of the sample the tone output is high (Q15). The square wave is
// box-filtered: step < 1/2 cycle, so at most one edge falls inside the
// sample. An ultrasonic tone is held high like a disabled one, so volume
// sample playback over a period-0 tone keeps working.
static inline uint32_t tone_fraction(int ch) {
    uint32_t step = ay.tone_step[ch];
    if (!step) return FRAC_ONE;
    uint32_t old_phase = ay.tone_phase[ch];
    uint32_t phase = old_phase + step;
    ay.tone_phase[ch] = phase;
    bool high = (phase & 0x80000000u) != 0;
    if (((old_phase ^ phase) & 0x80000000u) == 0u) return high ? FRAC_ONE : 0u;
    uint32_t after = (phase & 0x7fffffffu) >> 16;
    uint32_t span = step >> 16;
    if (!span) span = 1u;
    if (after > span) after = span;
    uint32_t frac_after = (after << 15) / span;
    return high ? frac_after : FRAC_ONE - frac_after;
}

int16_t ay8910_mix(void) {
    if (ay.env_restart_pending) {
        // Clear first: a write landing meanwhile restarts once more.
        ay.env_restart_pending = 0;
        env_restart();
    }

    // Šum: 17bitový LFSR s odbočkami 0 a 3. Several shifts can fall in one
    // sample (periods 1-3); the output is their average.
    uint32_t noise_frac;
    {
        uint32_t acc = ay.noise_acc + ay.noise_step;
        uint32_t shifts = acc >> RATE_SHIFT;
        ay.noise_acc = acc & RATE_MASK;
        uint32_t high = ay.noise_out;
        for (uint32_t i = 0; i < shifts; ++i) {
            uint32_t feedback = (ay.noise_lfsr ^ (ay.noise_lfsr >> 3)) & 1u;
            ay.noise_lfsr = (ay.noise_lfsr >> 1) | (feedback << 16);
            ay.noise_out = (uint8_t)(ay.noise_lfsr & 1u);
            high += ay.noise_out;
        }
        noise_frac = shifts ? high * FRAC_ONE / (shifts + 1u)
                            : (high ? FRAC_ONE : 0u);
    }

    // Obálka: jeden ze šestnácti kroků průběhu, nebo průměr několika, když
    // jich do vzorku padne víc (malé periody, "bzučák").
    uint32_t env_amp;
    {
        uint32_t acc = ay.env_acc + ay.env_step;
        uint32_t steps = acc >> RATE_SHIFT;
        ay.env_acc = acc & RATE_MASK;
        uint32_t sum = volume_table[ay.env_level & 0x0fu];
        for (uint32_t i = 0; i < steps; ++i) {
            env_advance();
            sum += volume_table[ay.env_level & 0x0fu];
        }
        env_amp = steps ? sum / (steps + 1u) : sum;
    }

    uint8_t mixer = ay.regs[R_MIXER];
    int32_t mix = 0;
    for (int ch = 0; ch < 3; ++ch) {
        uint32_t tone = tone_fraction(ch);       // phase always runs
        // Odpojený kanál drží jedničku, proto se obě větve násobí (AND).
        if ((mixer >> ch) & 1u) tone = FRAC_ONE;
        uint32_t noise = ((mixer >> (ch + 3)) & 1u) ? FRAC_ONE : noise_frac;
        int32_t level = (int32_t)((tone * noise) >> 15);   // 0..FRAC_ONE

        uint8_t vol = ay.regs[R_VOL_A + ch];
        int32_t amp = (vol & 0x10u) ? (int32_t)env_amp
                                    : (int32_t)volume_table[vol & 0x0fu];
        // High for the whole sample = +amp, low = -amp.
        mix += (amp * (2 * level - (int32_t)FRAC_ONE)) / (int32_t)FRAC_ONE;
    }
    return (int16_t)mix;
}
