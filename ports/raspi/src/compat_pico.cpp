// Pico SDK runtime pieces used by picoM8's shared code (compat/pico/*.h),
// implemented with Circle.
#include <circle/spinlock.h>
#include <circle/timer.h>

extern "C" {
#include "compat/pico/critical_section.h"
#include "compat/pico/stdlib.h"
#include "compat/pico/time.h"
}

#include "circle_audio.h"

// ---------------------------------------------------------------------
// critical_section_t -> CSpinLock at IRQ_LEVEL: IRQs off on this core and
// a spin lock against the others, just like on the RP2040.
// ---------------------------------------------------------------------
void critical_section_init(critical_section_t *cs) {
    cs->lock = new CSpinLock(IRQ_LEVEL);
}

void critical_section_enter_blocking(critical_section_t *cs) {
    static_cast<CSpinLock *>(cs->lock)->Acquire();
}

void critical_section_exit(critical_section_t *cs) {
    static_cast<CSpinLock *>(cs->lock)->Release();
}

// ---------------------------------------------------------------------
// Time: the free-running 1 MHz system timer, usable from every core.
// ---------------------------------------------------------------------
uint64_t time_us_64(void) { return CTimer::GetClockTicks64(); }

void sleep_us(uint64_t us) {
    uint64_t end = CTimer::GetClockTicks64() + us;
    while (CTimer::GetClockTicks64() < end) {
    }
}

void sleep_ms(uint32_t ms) { sleep_us((uint64_t)ms * 1000u); }

// ---------------------------------------------------------------------
// Repeating timer: only the sound generator registers one; the PWM sound
// device calls it once per output sample.
// ---------------------------------------------------------------------
bool add_repeating_timer_us(int64_t delay_us,
                            repeating_timer_callback_t callback,
                            void *user_data, repeating_timer_t *out) {
    out->delay_us = delay_us;
    out->callback = callback;
    out->user_data = user_data;
    raspim8_audio_set_generator(out);
    return true;
}
