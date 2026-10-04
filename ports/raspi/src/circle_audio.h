// PWM audio on the Pi 3.5 mm jack, fed by picoM8's sample generator
// (devices/sn76489.c, which also mixes AY-3-8910 and the machines'
// built-in beepers).
#ifndef RASPIM8_CIRCLE_AUDIO_H
#define RASPIM8_CIRCLE_AUDIO_H

#include <stdint.h>

extern "C" {
#include "compat/pico/time.h"
}

// Called by add_repeating_timer_us(): the callback that produces one
// sample and leaves it in raspim8_audio_set_level().
void raspim8_audio_set_generator(repeating_timer_t *timer);

#include <circle/interrupt.h>
#include <circle/sound/pwmsoundbasedevice.h>

class CRaspiM8Sound : public CPWMSoundBaseDevice {
public:
    explicit CRaspiM8Sound(CInterruptSystem *interrupt);

protected:
    unsigned GetChunk(u32 *buffer, unsigned chunk_size) override;
};

#endif
