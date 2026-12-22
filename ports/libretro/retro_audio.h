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
// Stroje bez vlastního zvukového výstupu (SORD M5, MSX): na konci snímku
// dogeneruje vzorky samotného PSG. Zlomek vzorku se přenáší do dalšího
// snímku, takže při 60 Hz (520,83 vzorku) nic neujíždí.
void retro_audio_psg_frame(double fps);

#ifdef __cplusplus
}
#endif

#endif
