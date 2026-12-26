// =====================================================================
// retro_audio.h — výstup vzorků zvuku pro libretro frontend.
// ---------------------------------------------------------------------
// Na RP2040 tahá vzorky timer IRQ na Core 1. Tady žádné druhé jádro
// není: vzorky vznikají synchronně s emulací, vždy když stroj odbije
// dalších 64 T-taktů (Ondra) nebo odpovídající díl (PMD 85). Za jeden
// snímek Ondry je to přesně 39936 / 64 = 624 vzorků při 31 250 Hz.
// =====================================================================
#ifndef PICOM8_RETRO_AUDIO_H
#define PICOM8_RETRO_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Vzorky nasbírané od posledního vyzvednutí (stereo, prokládaně L/R).
void retro_audio_take(const int16_t **data, size_t *frames);
// Zahodí nasbírané vzorky (zahřívací snímky, menu).
void retro_audio_discard(void);
// Machines without their own sound output (SORD M5): samples of the bare
// PSG follow the CPU. Before each PSG write the machine calls
// retro_audio_psg_sync() with the T-states elapsed in the current frame, so
// the write lands at its real time; retro_audio_psg_frame_end() fills the
// rest of the frame and starts the next one. The fraction of a sample is
// carried over, so nothing drifts at 50 or 60 Hz.
void retro_audio_psg_sync(uint32_t frame_tstates, uint32_t cpu_hz);
void retro_audio_psg_frame_end(uint32_t frame_tstates, uint32_t cpu_hz);

#ifdef __cplusplus
}
#endif

#endif
