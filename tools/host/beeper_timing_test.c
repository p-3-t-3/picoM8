// Include the real mixer so tests can observe generated samples before PWM.
#include "../../src/devices/sn76489.c"
#include <assert.h>
#include <stdio.h>

void critical_section_init(critical_section_t *cs) { cs->lock = NULL; }
static unsigned lock_entries;
void critical_section_enter_blocking(critical_section_t *cs) { (void)cs; ++lock_entries; }
void critical_section_exit(critical_section_t *cs) { (void)cs; }
void raspim8_audio_set_level(uint16_t level) { (void)level; }
bool add_repeating_timer_us(int64_t delay, repeating_timer_callback_t cb,
                            void *ctx, repeating_timer_t *timer) {
    (void)delay; (void)cb; (void)ctx; (void)timer;
    return true;
}

static uint32_t random_state = 1;
static uint32_t random_word(void) {
    random_state = random_state * 1664525u + 1013904223u;
    return random_state;
}

static void timing(uint32_t hz, int pmd) {
    uint32_t accum = 0, phase1 = 0, phase4 = 0, bits = 0;
    uint32_t step1 = (uint32_t)(((uint64_t)(pmd ? 1000u : 1900u) << 32) / hz);
    uint32_t step4 = (uint32_t)(((uint64_t)4000u << 32) / hz);
    unsigned sample_count = 0;
    if (pmd) sn76489_pmd85_reset();
    else sn76489_beeper_reset(hz, 1900);
    for (unsigned i = 0; i < 40000; ++i) {
        uint32_t cycles = i % 257 ? random_word() % 24 : 4096;
        if ((uint64_t)cycles * SN76489_SAMPLE_HZ / hz > 1024)
            cycles = hz / SN76489_SAMPLE_HZ * 1024;
        uint8_t next_bits = (uint8_t)(random_word() & 3u);
        if (pmd) {
            sn76489_pmd85_set_bits(next_bits);
            sn76489_pmd85_advance(cycles);
        } else {
            bits = next_bits & 1;
            sn76489_beeper_advance((uint8_t)bits, cycles);
        }
        // Independent reference: advance one emulated clock at a time.
        for (uint32_t t = 0; t < cycles; ++t) {
            phase1 += step1; phase4 += step4;
            accum += SN76489_SAMPLE_HZ;
            if (accum < hz) continue;
            accum -= hz;
            int16_t expected = 0;
            if (bits & 1) expected += (phase1 & 0x80000000u) ? (pmd ? 512 : 1400) : -(pmd ? 512 : 1400);
            if (pmd && (bits & 2)) expected += (phase4 & 0x80000000u) ? 512 : -512;
            assert(fifo.head != fifo.tail);
            assert(sample_fifo_pop() == expected);
            ++sample_count;
        }
        if (pmd) bits = next_bits;
        assert(fifo.head == fifo.tail && !fifo.overrun && !fifo.underrun);
        if (pmd) {
            assert(psg.pmd85_sample_accum == accum);
            assert(psg.pmd85_phase_1k == phase1 && psg.pmd85_phase_4k == phase4);
        } else {
            assert(beeper_accum == accum && beeper_phase == phase1);
        }
        // Menu suspension must preserve the next sample's clock position.
        if (i % 997 == 0) {
            sn76489_audio_suspend();
            sn76489_audio_resume();
        }
    }
    assert(sample_count > 10000);
}

int main(void) {
    sn76489_audio_init(0);
    timing(2000000, 0); // SAPI-1: exactly 64 emulated clocks per sample.
    timing(2048000, 1); // PMD 85: fractional sample intervals.
    timing(1789773, 0); // Generic beeper with fractional sample intervals.
    timing(SN76489_SAMPLE_HZ, 0); // One sample on each clock.
    puts("Beeper timing: exact sample counts/waveforms, instruction boundaries, long advances, reset and menu resume passed");
    return 0;
}
