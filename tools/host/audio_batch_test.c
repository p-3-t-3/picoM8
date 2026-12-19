#include <math.h>
#define main unbatched_reference_tests
#include "beeper_timing_test.c"
#undef main

static void batched_stream(uint32_t hz, int pmd) {
    static int16_t expected[4096];
    uint32_t head = 0, tail = 0, accum = 0, phase1 = 0, phase4 = 0;
    uint32_t step1 = (uint32_t)(((uint64_t)(pmd ? 1000u : 1900u) << 32) / hz);
    uint32_t step4 = (uint32_t)(((uint64_t)4000u << 32) / hz);
    uint8_t bits = 0;
    unsigned checked = 0;
    if (pmd) sn76489_pmd85_reset(); else sn76489_beeper_reset(hz, 1900);
    for (unsigned i = 0; i < 40000; ++i) {
        uint32_t cycles = i % 257 ? random_word() % 24 : 4096;
        if ((uint64_t)cycles * SN76489_SAMPLE_HZ / hz > 1024)
            cycles = hz / SN76489_SAMPLE_HZ * 1024;
        // Include long stable gates, dense edges, zero advances and long advances.
        uint8_t next = i % 113 < 80 ? bits : (uint8_t)(random_word() & (pmd ? 3 : 1));
        if (pmd) {
            sn76489_pmd85_set_bits(next);
            sn76489_pmd85_clock(cycles);
        } else {
            bits = next;
            sn76489_beeper_clock(bits, cycles);
        }
        for (uint32_t t = 0; t < cycles; ++t) {
            phase1 += step1; phase4 += step4; accum += SN76489_SAMPLE_HZ;
            if (accum < hz) continue;
            accum -= hz;
            int16_t value = 0;
            if (bits & 1) value += (phase1 & 0x80000000u) ? (pmd ? 512 : 1400) : -(pmd ? 512 : 1400);
            if (pmd && (bits & 2)) value += (phase4 & 0x80000000u) ? 512 : -512;
            assert(head - tail < 4096); expected[head++ & 4095] = value;
        }
        if (pmd) bits = next;
        if (i % 313 == 0 || i == 39999) sn76489_audio_flush();
        while (fifo.head != fifo.tail) {
            assert(tail < head && sample_fifo_pop() == expected[tail++ & 4095]); ++checked;
        }
        assert(!fifo.overrun && !fifo.underrun);
        if (i % 313 == 0 || i == 39999) {
            assert(tail == head);
            if (pmd) assert(psg.pmd85_phase_1k == phase1 && psg.pmd85_phase_4k == phase4 && psg.pmd85_sample_accum == accum);
            else assert(beeper_phase == phase1 && beeper_accum == accum);
        }
        if (i % 997 == 0) {
            // Suspension flushes the final fractional batch before saving phase.
            // Like the original mixer, the menu then discards queued old audio.
            sn76489_audio_suspend();
            assert(!sn76489_pmd85_batch.pending && !sn76489_beeper_batch.pending);
            if (pmd) assert(psg.pmd85_phase_1k == phase1 && psg.pmd85_sample_accum == accum);
            else assert(beeper_phase == phase1 && beeper_accum == accum);
            tail = head; sn76489_audio_resume();
        }
    }
    assert(checked > 10000);
}

static void lock_reduction(void) {
    sn76489_beeper_reset(2000000, 2000);
    unsigned before = lock_entries;
    for (unsigned i = 0; i < 8000; ++i) sn76489_beeper_clock(1, 4);
    sn76489_audio_flush();
    assert(lock_entries - before < 1000 && !fifo.overrun);
    sn76489_pmd85_reset(); sn76489_pmd85_set_bits(1);
    before = lock_entries;
    for (unsigned i = 0; i < 8000; ++i) sn76489_pmd85_clock(5);
    sn76489_audio_flush();
    assert(lock_entries - before < 1000 && !fifo.overrun);
}

static void instruction_edges(void) {
    // PMD changes become audible after the writing instruction. Multiple pin
    // writes before a clock advance must retain the final pending value.
    sn76489_pmd85_reset(); sn76489_pmd85_clock(63);
    sn76489_pmd85_set_bits(1); sn76489_pmd85_set_bits(2);
    sn76489_pmd85_clock(3); sn76489_audio_flush();
    assert(fifo.head != fifo.tail && sample_fifo_pop() == 0 && psg.pmd85_bits == 2);
    // SAPI's current gate applies to the writing instruction itself.
    sn76489_beeper_reset(2000000, 2000);
    sn76489_beeper_clock(0, 63); sn76489_beeper_clock(1, 1); sn76489_audio_flush();
    assert(fifo.head != fifo.tail && sample_fifo_pop() == -1400);
}

// Ondra cassette output plus built-in tone against an independent model that
// holds level and tone sign for every T-state, as the unbatched mixer did per
// instruction. Tone writes precede the writing instruction's clock. A change
// to a non-zero tone first plays the multivibrator's 400 T half-sine pulse,
// then the square wave starts from phase 0 (low half first).
static int16_t ondra_pulse(uint32_t t) {
    return (int16_t)lround(384.0 * sin(3.14159265358979323846 * ((t >> 3) + 0.5) / 50.0));
}

static void ondra_cassette_stream(void) {
    static const uint16_t freqs[8] = { 0, 384, 606, 827, 1366, 1508, 1615, 1753 };
    static int16_t expected[4096];
    uint32_t head = 0, tail = 0, phase = psg.ondra_phase, t64 = 0, burst = 400;
    int32_t accum = 0;
    uint8_t level = 0, tone = 0;
    unsigned pulses = 0;
    unsigned checked = 0;
    sn76489_reset();
    sn76489_cassette_reset(0);
    phase = psg.ondra_phase;
    for (unsigned i = 0; i < 60000; ++i) {
        uint32_t cycles = i % 509 ? 4 + random_word() % 20 : 3000;
        if (i % 97 == 0) {
            uint8_t next = (uint8_t)(random_word() & 7);
            if (next != tone) burst = next ? 0 : 400;
            if (next && next != tone) ++pulses;
            tone = next;
            sn76489_set_ondra_sources(tone, level);
        }
        if (i % 41 == 0) level = (uint8_t)(random_word() & 1);
        sn76489_cassette_clock(level, cycles);
        uint32_t step = (uint32_t)(((uint64_t)freqs[tone] << 32) / 2000000u);
        for (uint32_t t = 0; t < cycles; ++t) {
            if (level) accum += 384;
            if (tone && burst < 400) {
                accum += ondra_pulse(burst);
                if (++burst == 400) phase = 0;
            } else if (tone) {
                accum += (phase & 0x80000000u) ? 384 : -384;
                phase += step;
            }
            if (++t64 < 64) continue;
            t64 = 0;
            int16_t value = accum >= 0 ? (int16_t)((accum + 32) / 64)
                                       : (int16_t)-((-accum + 32) / 64);
            accum = 0;
            assert(head - tail < 4096); expected[head++ & 4095] = value;
        }
        if (i % 211 == 0 || i == 59999) sn76489_audio_flush();
        while (fifo.head != fifo.tail) {
            assert(tail < head && sample_fifo_pop() == expected[tail++ & 4095]); ++checked;
        }
        assert(!fifo.overrun);
        if (i % 211 == 0 || i == 59999)
            assert(tail == head && psg.ondra_phase == phase &&
                   psg.cassette_phase_tstates == t64 && psg.ondra_mix_accum == accum &&
                   psg.ondra_burst_t == burst);
    }
    assert(checked > 15000 && pulses > 100);

    // Batching collapses the per-instruction lock of the unbatched mixer.
    sn76489_cassette_reset(1);
    unsigned before = lock_entries;
    for (unsigned i = 0; i < 8000; ++i) sn76489_cassette_clock(1, 4);
    sn76489_audio_flush();
    assert(lock_entries - before < 1000);
}

int main(void) {
    unbatched_reference_tests();
    batched_stream(2000000, 0); batched_stream(2048000, 1);
    batched_stream(1789773, 0); batched_stream(SN76489_SAMPLE_HZ, 0);
    instruction_edges();
    lock_reduction();
    ondra_cassette_stream();
    puts("Audio batch: Ondra cassette/tone with multivibrator pulses and PMD/SAPI sample-for-sample reference match, exact phases, sound edges, frame/menu flushes and reduced lock acquisitions passed");
    return 0;
}
