#ifndef PICOM8_TAPE_OVERLAY_H
#define PICOM8_TAPE_OVERLAY_H
#include "../core/machine.h"

#ifdef __cplusplus
extern "C" {
#endif

// Render core, before video_consume(): compose the cassette with machine rows.
// Hide two seconds after reaching 100%; rewind/new media makes it visible again.
void tape_overlay_prepare(const machine_iface_t *machine, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
#endif
