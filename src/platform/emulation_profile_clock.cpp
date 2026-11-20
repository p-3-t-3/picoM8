#include "emulation_profile.h"
#if PICOM8_PROFILE_8080
#include <Arduino.h>
#include "../core/hot_sections.h"

extern "C" uint32_t PICOM8_HOT_FUNC(emuprof_clock)(void) {
    // Use the framework's existing per-core cycle counter. Do not replace its
    // SysTick handler or reconfigure its timer. Unsigned subtraction wraps.
    return rp2040.getCycleCount();
}
#endif
