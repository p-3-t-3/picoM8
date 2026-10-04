#ifndef SN76489_H
#define SN76489_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Melodik pro Ondru pouziva SN76489 s krystalem 4 MHz.
#define SN76489_CLOCK_HZ 4000000u
#define SN76489_SAMPLE_HZ 31250u

void sn76489_reset(void);
void sn76489_write(uint8_t value);
void sn76489_set_ondra_sources(uint8_t tone, uint8_t cassette_level);
void sn76489_tape_monitor_set(uint8_t active, uint8_t level);
void sn76489_cassette_reset(uint8_t cassette_level);
void sn76489_cassette_advance(uint8_t cassette_level, uint32_t tstates);
void sn76489_pmd85_reset(void);
void sn76489_pmd85_set_bits(uint8_t bits);
void sn76489_pmd85_advance(uint32_t tstates);

// Inicializuje PWM výstup a periodický generátor vzorků.
// Volat z Core 1, aby audio IRQ nezatěžovalo emulaci Z80 na Core 0.
void sn76489_audio_init(unsigned int gpio_pin);
void sn76489_set_master_volume(uint8_t volume); // 0..255
void sn76489_audio_suspend(void);
void sn76489_audio_resume(void);

#ifdef __cplusplus
}
#endif

#endif
