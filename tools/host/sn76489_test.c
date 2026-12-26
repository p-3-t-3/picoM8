// SN76489 chip behaviour: ultrasonic tones, box-filtered square waves,
// noise LFSR restarts and data bytes. Includes the real mixer so the test
// can call its internal helpers (refresh_steps, tone_sample, LFSR clock).
#include "../../src/devices/sn76489.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void critical_section_init(critical_section_t *cs) { cs->lock = NULL; }
void critical_section_enter_blocking(critical_section_t *cs) { (void)cs; }
void critical_section_exit(critical_section_t *cs) { (void)cs; }
void raspim8_audio_set_level(uint16_t level) { (void)level; }
bool add_repeating_timer_us(int64_t delay, repeating_timer_callback_t cb,
                            void *ctx, repeating_timer_t *timer) {
    (void)delay; (void)cb; (void)ctx; (void)timer;
    return true;
}

// Period (latch + data byte) and volume of one tone channel.
static void tone(int ch, int period, int vol) {
    sn76489_write((uint8_t)(0x80 | (ch << 5) | (period & 15)));
    sn76489_write((uint8_t)((period >> 4) & 63));
    sn76489_write((uint8_t)(0x90 | (ch << 5) | vol));
}

static void test_ultrasonic_tone(void) {
    // Period 1 is far above Nyquist: a steady high level that follows the
    // volume register (sample playback through the volume register).
    tone(0, 1, 0);
    refresh_steps();
    assert(psg.tone_step[0] == 0 && audio_audible());
    assert(tone_sample(0, 1024) == 1024 && tone_sample(0, 1024) == 1024);
    tone(0, 1, 15);
}

static void test_box_filter(void) {
    // ~11.2 kHz: no DC, values stay within +-amp, most samples fall
    // between the levels because an edge lands inside them.
    tone(1, 10, 0);
    refresh_steps();
    long sum = 0;
    int mid = 0;
    for (int i = 0; i < 31250; ++i) {
        int v = tone_sample(1, 1024);
        assert(v >= -1024 && v <= 1024);
        sum += v;
        if (v > -1024 && v < 1024) ++mid;
    }
    assert(labs(sum / 31250) < 8 && mid > 10000);

    // ~112 Hz: an exact square except the one sample per edge (~224/s).
    tone(2, 1000, 0);
    refresh_steps();
    mid = 0;
    for (int i = 0; i < 31250; ++i) {
        int v = tone_sample(2, 1024);
        if (v > -1024 && v < 1024) ++mid;
    }
    assert(mid > 150 && mid < 260);
}

static void test_noise_restart(void) {
    // Rewriting the same noise mode restarts the LFSR.
    sn76489_write(0xE4);
    refresh_steps();
    for (int i = 0; i < 50; ++i) clock_noise_lfsr();
    assert(psg.lfsr != 0x10000u);
    sn76489_write(0xE4);
    refresh_steps();
    assert(psg.lfsr == 0x10000u);

    // A data byte with the noise register latched sets the mode and
    // restarts the LFSR too.
    for (int i = 0; i < 50; ++i) clock_noise_lfsr();
    sn76489_write(0x01);
    refresh_steps();
    assert(psg.noise_ctrl == 1 && psg.lfsr == 0x10000u);
}

static void test_volume_data_byte(void) {
    sn76489_write(0xD0);
    sn76489_write(0x07);
    assert(psg.volume[2] == 7);
}

int main(void) {
    sn76489_reset();
    sn76489_set_clock(3579545u);    // SORD M5
    test_ultrasonic_tone();
    test_box_filter();
    test_noise_restart();
    test_volume_data_byte();
    puts("sn76489_test: ok");
    return 0;
}
