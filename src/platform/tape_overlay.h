#ifndef PICOM8_TAPE_OVERLAY_H
#define PICOM8_TAPE_OVERLAY_H
#include "../core/machine.h"

#ifdef __cplusplus
extern "C" {
#endif

// Status strip over the top picture rows: the machine's LEDs on the left,
// the cassette on the right.
enum {
    LED_STRIP_AUTO,     // for 2 s after any LED change
    LED_STRIP_ALWAYS,
    LED_STRIP_OFF,
    LED_STRIP_MODES
};

// Render core, before video_consume(): compose the strip with machine rows.
// The cassette hides two seconds after reaching 100%; rewind/new media makes
// it visible again. tape_overlay_prepare() shows LEDs in LED_STRIP_AUTO.
void tape_overlay_prepare(const machine_iface_t *machine, uint32_t now_ms);
void tape_overlay_prepare_leds(const machine_iface_t *machine, uint32_t now_ms,
                               int led_mode);

#ifdef __cplusplus
}
#endif
#endif
