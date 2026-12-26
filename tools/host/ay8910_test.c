// AY-3-8910 chip behaviour: sample playback through disabled channels,
// small periods, ultrasonic tones, box-filtered square waves, envelope
// shapes and restarts, register masks and reset state. Includes the real
// chip so the test can look at its internal state.
#include "../../src/devices/ay8910.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define SAMPLE_HZ 31250u

static void psg(uint8_t reg, uint8_t value) {
    ay8910_write_addr(reg);
    ay8910_write_data(value);
}

static uint8_t psg_read(uint8_t reg) {
    ay8910_write_addr(reg);
    return ay8910_read_data();
}

static void test_reset_and_masks(void) {
    ay8910_reset();
    assert(psg_read(R_MIXER) == 0);         // the chip clears every register
    assert(psg_read(R_IO_B) == 0xff);       // input port B floats high
    assert(!ay8910_audible());

    static const struct { uint8_t reg, mask; } masks[] = {
        { 0, 0xff }, { 1, 0x0f }, { 3, 0x0f }, { 5, 0x0f }, { 6, 0x1f },
        { 7, 0xff }, { 8, 0x1f }, { 9, 0x1f }, { 10, 0x1f }, { 11, 0xff },
        { 12, 0xff }, { 13, 0x0f },
    };
    for (unsigned i = 0; i < sizeof masks / sizeof masks[0]; ++i) {
        psg(masks[i].reg, 0xff);
        assert(psg_read(masks[i].reg) == masks[i].mask);
    }
    ay8910_reset();
}

static void test_sample_playback(void) {
    // MSX sample playback: every tone and noise off, the volume register
    // carries the waveform. It must count as audible and follow the volume.
    ay8910_reset();
    psg(R_MIXER, 0xbf);
    assert(!ay8910_audible());
    for (int v = 1; v < 16; ++v) {
        psg(R_VOL_A, (uint8_t)v);
        assert(ay8910_audible());
        assert(ay8910_mix() == volume_table[v]);
    }
    psg(R_VOL_A, 0);
    assert(!ay8910_audible());
}

static void test_small_periods(void) {
    ay8910_reset();
    // Periods 1-3 used to overflow the 32-bit step. 1789772 / 16 / 31250
    // = 3.58 events per sample at period 1.
    psg(6, 1);
    assert(ay.noise_step >> RATE_SHIFT == 3);
    psg(11, 1); psg(12, 0);
    assert(ay.env_step >> RATE_SHIFT == 3);
    // Tone periods <= 7 are at or above Nyquist: held high.
    for (uint8_t p = 0; p <= 7; ++p) { psg(0, p); assert(ay.tone_step[0] == 0); }
    psg(0, 8);
    assert(ay.tone_step[0] != 0);

    // Noise at period 1 shifts ~3.58 times per sample.
    psg(6, 1);
    uint32_t lfsr = ay.noise_lfsr, shifts = 0;
    psg(R_MIXER, 0x37);                     // noise on channel A only
    psg(R_VOL_A, 15);
    for (unsigned i = 0; i < SAMPLE_HZ; ++i) {
        ay8910_mix();
        while (lfsr != ay.noise_lfsr) {
            uint32_t feedback = (lfsr ^ (lfsr >> 3)) & 1u;
            lfsr = (lfsr >> 1) | (feedback << 16);
            ++shifts;
        }
    }
    assert(abs((int)shifts - 1789772 / 16) < 4);
    ay8910_reset();
}

static void test_box_filter(void) {
    ay8910_reset();
    psg(R_MIXER, 0x3e);                     // tone A only
    psg(R_VOL_A, 15);
    psg(0, 10); psg(1, 0);                  // 11.2 kHz
    long sum = 0;
    int mid = 0;
    for (unsigned i = 0; i < SAMPLE_HZ; ++i) {
        int v = ay8910_mix();
        assert(v >= -2048 && v <= 2048);
        sum += v;
        if (v > -2048 && v < 2048) ++mid;
    }
    assert(labs(sum / (long)SAMPLE_HZ) < 16 && mid > 10000);

    psg(0, 0x00); psg(1, 0x04);             // period 1024, ~109 Hz
    mid = 0;
    for (unsigned i = 0; i < SAMPLE_HZ; ++i) {
        int v = ay8910_mix();
        if (v > -2048 && v < 2048) ++mid;
    }
    assert(mid > 150 && mid < 260);         // only the ~218 edge samples
    ay8910_reset();
}

// Levels of one shape over three cycles of 16 steps, from the restart.
static void shape_levels(uint8_t shape, uint8_t out[48]) {
    ay8910_reset();
    psg(R_ENV_SHAPE, shape);
    assert(ay.env_restart_pending && ay8910_audible());
    ay.env_step = 0;                        // step by hand below
    ay8910_mix();
    assert(!ay.env_restart_pending);
    for (int i = 0; i < 48; ++i) {
        out[i] = ay.env_level;
        env_advance();
    }
}

static void test_envelope_shapes(void) {
    for (uint8_t shape = 0; shape < 16; ++shape) {
        uint8_t got[48];
        shape_levels(shape, got);
        for (int i = 0; i < 48; ++i) {
            int cycle = i / 16, step = i % 16;
            int up = (shape & 4) != 0;
            int expected;
            if (!(shape & 8)) {             // one ramp, then silence
                expected = cycle ? 0 : (up ? step : 15 - step);
            } else if (shape & 1) {         // one ramp, then hold
                int end = up ? 15 : 0;
                if (shape & 2) end = 15 - end;
                expected = cycle ? end : (up ? step : 15 - step);
            } else {                        // repeat, maybe alternating
                int rising = up ^ ((shape & 2) ? (cycle & 1) : 0);
                expected = rising ? step : 15 - step;
            }
            assert(got[i] == expected);
        }
    }

    // A restart while the envelope runs starts the shape again.
    ay8910_reset();
    psg(11, 1); psg(12, 0);
    psg(R_ENV_SHAPE, 0x08);
    for (int i = 0; i < 3; ++i) ay8910_mix();
    assert(ay.env_level != 15);
    psg(R_ENV_SHAPE, 0x08);
    ay.env_step = 0;
    ay8910_mix();
    assert(ay.env_level == 15);
    ay8910_reset();
}

int main(void) {
    ay8910_init(AY8910_MSX_CLOCK_HZ, SAMPLE_HZ);
    test_reset_and_masks();
    test_sample_playback();
    test_small_periods();
    test_box_filter();
    test_envelope_shapes();
    puts("ay8910_test: ok");
    return 0;
}
