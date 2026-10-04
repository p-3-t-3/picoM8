// The RP2040 build runs the generator from a 31.25 kHz timer IRQ and
// writes each sample into a PWM compare register. Here the PWM sound
// device asks for a chunk of samples from its DMA interrupt (Core 0) and
// the generator is simply called once per sample, so the sample rate is
// exactly the audio clock.
#include "circle_audio.h"

extern "C" {
#include "sn76489.h"
#include "compat/hardware/pwm.h"
}

// Two DMA buffers of 512 stereo frames each: 16 ms at 31.25 kHz, so the
// sound lags the picture by roughly two emulated frames.
#define RASPIM8_AUDIO_CHUNK 1024u

static repeating_timer_t *volatile generator;
static volatile uint16_t level = 128;

void raspim8_audio_set_generator(repeating_timer_t *timer) { generator = timer; }

extern "C" void raspim8_audio_set_level(uint16_t value) { level = value; }

CRaspiM8Sound::CRaspiM8Sound(CInterruptSystem *interrupt)
    : CPWMSoundBaseDevice(interrupt, SN76489_SAMPLE_HZ, RASPIM8_AUDIO_CHUNK) {}

unsigned CRaspiM8Sound::GetChunk(u32 *buffer, unsigned chunk_size) {
    const unsigned min = (unsigned)GetRangeMin();
    const unsigned span = (unsigned)GetRangeMax() - min;
    repeating_timer_t *timer = generator;

    for (unsigned i = 0; i < chunk_size; i += 2) {
        if (timer) timer->callback(timer);
        u32 value = min + (u32)level * span / 255u;
        buffer[i] = value;
        buffer[i + 1] = value;
    }
    return chunk_size;
}
