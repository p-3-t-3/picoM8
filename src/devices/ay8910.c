#include "ay8910.h"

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
};

// Logaritmická stupnice po ~3 dB (krok = odmocnina ze dvou), 16 úrovní.
// Plný kanál je 2048. Mixér dělí součet >>5 a násobí master hlasitostí,
// takže z tišších úrovní zbývá pár kroků PWM: při 1000 vycházela běžná
// hlasitost 8 (výchozí V8 v BASICu) na jediný krok, tedy ticho. Tři
// kanály naplno dají 6144, což po zeslabení stále projde bez ořezu.
static const uint16_t volume_table[16] = {
    0,   18,  25,  36,  51,  72,  102, 145,
    205, 290, 410, 579, 819, 1159, 1638, 2048
};

static struct {
    uint8_t regs[REG_COUNT];
    uint8_t addr;

    uint32_t tone_phase[3];
    uint32_t tone_step[3];
    uint8_t  tone_out[3];

    uint32_t noise_phase;
    uint32_t noise_step;
    uint32_t noise_lfsr;
    uint8_t  noise_out;

    uint32_t env_phase;
    uint32_t env_step;
    uint8_t  env_step_index;      // 0..15 v aktuálním průběhu
    uint8_t  env_level;           // 0..15 hlasitost z obálky
    uint8_t  env_attack;          // stoupá, nebo klesá
    uint8_t  env_holding;

    uint32_t clock_hz;
    uint32_t sample_hz;
} ay;

// Fáze je 32bitová: přetečení = jedna perioda. Tón se přepíná v polovině
// (proto práh 2^31), šum a obálka tikají jednou za periodu.
//
// Tón i šum běží na clock/(16*perioda). Obálka má v datasheetu frekvenci
// clock/(256*perioda) za celý průběh, a ten má 16 kroků, takže krok
// obálky vychází taky na clock/(16*perioda).
static uint32_t step_from_period(uint32_t period, uint32_t divider) {
    if (!period) period = 1;
    if (!ay.sample_hz) return 0;
    uint64_t hz = ((uint64_t)ay.clock_hz << 32) /
                  ((uint64_t)divider * period);
    return (uint32_t)(hz / ay.sample_hz);
}

static void refresh_tone(int ch) {
    uint32_t period = (uint32_t)(ay.regs[ch * 2] |
                                 ((ay.regs[ch * 2 + 1] & 0x0fu) << 8));
    ay.tone_step[ch] = step_from_period(period, 16u);
}

static void refresh_noise(void) {
    uint32_t period = ay.regs[6] & 0x1fu;
    ay.noise_step = step_from_period(period, 16u);
}

static void refresh_envelope(void) {
    uint32_t period = (uint32_t)(ay.regs[11] | (ay.regs[12] << 8));
    ay.env_step = step_from_period(period, 16u);
}

// Tvar obálky: bit 3 continue, bit 2 attack, bit 1 alternate, bit 0 hold.
static void env_restart(void) {
    uint8_t shape = ay.regs[R_ENV_SHAPE] & 0x0fu;
    ay.env_step_index = 0;
    ay.env_holding = 0;
    ay.env_attack = (shape & 0x04u) != 0u;          // attack = stoupá
    ay.env_level = ay.env_attack ? 0u : 15u;
    ay.env_phase = 0;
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
    memset(ay.regs, 0, sizeof ay.regs);
    ay.regs[R_MIXER] = 0x3fu;            // všechno odpojené = ticho
    ay.regs[R_IO_A] = 0xffu;
    ay.regs[15] = 0xffu;
    ay.addr = 0;

    memset(ay.tone_phase, 0, sizeof ay.tone_phase);
    memset(ay.tone_out, 0, sizeof ay.tone_out);
    ay.noise_phase = 0;
    ay.noise_lfsr = 1;
    ay.noise_out = 0;
    ay.env_phase = 0;
    ay.env_step_index = 0;
    ay.env_level = 0;
    ay.env_attack = 0;
    ay.env_holding = 1;

    for (int ch = 0; ch < 3; ++ch) refresh_tone(ch);
    refresh_noise();
    refresh_envelope();
}

void ay8910_write_addr(uint8_t value) {
    ay.addr = value & 0x0fu;
}

void ay8910_write_data(uint8_t value) {
    uint8_t reg = ay.addr;
    ay.regs[reg] = value;

    switch (reg) {
    case 0: case 1: refresh_tone(0); break;
    case 2: case 3: refresh_tone(1); break;
    case 4: case 5: refresh_tone(2); break;
    case 6: refresh_noise(); break;
    case 11: case 12: refresh_envelope(); break;
    case R_ENV_SHAPE:
        refresh_envelope();
        env_restart();                   // zápis tvaru obálku restartuje
        break;
    default: break;
    }
}

uint8_t ay8910_read_data(void) {
    if (ay.addr == R_IO_A && !(ay.regs[R_MIXER] & 0x40u))
        return port_a_reader ? port_a_reader(ay.regs[15]) : 0xffu;
    return ay.regs[ay.addr];
}

void ay8910_set_port_a_reader(ay8910_port_a_reader_t reader) {
    port_a_reader = reader;
}

int ay8910_audible(void) {
    for (int ch = 0; ch < 3; ++ch) {
        uint8_t vol = ay.regs[R_VOL_A + ch];
        uint8_t tone_off = (ay.regs[R_MIXER] >> ch) & 1u;
        uint8_t noise_off = (ay.regs[R_MIXER] >> (ch + 3)) & 1u;
        if (tone_off && noise_off) continue;
        if (vol & 0x10u) return 1;       // řízeno obálkou
        if (vol & 0x0fu) return 1;
    }
    return 0;
}

int16_t ay8910_mix(void) {
    // Šum: 17bitový LFSR s odbočkami 0 a 3, tiká jednou za periodu.
    uint32_t prev_phase = ay.noise_phase;
    ay.noise_phase += ay.noise_step;
    if (ay.noise_phase < prev_phase) {          // přetečení = perioda
        uint32_t feedback = (ay.noise_lfsr ^ (ay.noise_lfsr >> 3)) & 1u;
        ay.noise_lfsr = (ay.noise_lfsr >> 1) | (feedback << 16);
        ay.noise_out = (uint8_t)(ay.noise_lfsr & 1u);
    }

    // Obálka: jeden ze šestnácti kroků průběhu.
    if (ay.env_step) {
        prev_phase = ay.env_phase;
        ay.env_phase += ay.env_step;
        if (ay.env_phase < prev_phase) env_advance();
    }

    int32_t mix = 0;
    for (int ch = 0; ch < 3; ++ch) {
        ay.tone_phase[ch] += ay.tone_step[ch];
        if (ay.tone_phase[ch] >= 0x80000000u) {
            ay.tone_phase[ch] -= 0x80000000u;
            ay.tone_out[ch] ^= 1u;
        }

        uint8_t tone_off = (ay.regs[R_MIXER] >> ch) & 1u;
        uint8_t noise_off = (ay.regs[R_MIXER] >> (ch + 3)) & 1u;
        // Odpojený kanál drží jedničku, proto se obě větve sčítají přes AND.
        uint8_t level = (uint8_t)((tone_off || ay.tone_out[ch]) &&
                                  (noise_off || ay.noise_out));

        uint8_t vol = ay.regs[R_VOL_A + ch];
        uint8_t amp_index = (vol & 0x10u) ? ay.env_level : (vol & 0x0fu);
        int32_t amp = volume_table[amp_index & 0x0fu];
        mix += level ? amp : -amp;
    }
    return (int16_t)mix;
}
