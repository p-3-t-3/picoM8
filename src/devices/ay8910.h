// =====================================================================
// ay8910.h — zvukový obvod AY-3-8910 (PSG) jako sdílená periferie.
// ---------------------------------------------------------------------
// Tři obdélníkové kanály, šum a obálka. Na MSX1 visí na portech A0
// (adresa), A1 (zápis dat) a A2 (čtení dat) a běží na polovině taktu
// procesoru, tedy 1,7897725 MHz.
//
// Registry píše stroj na Core 0, vzorky skládá zvukový časovač na Core 1
// (viz sn76489.c, který je společný mixér a PWM výstup). Modul je čisté
// C bez pico-sdk, takže se dá zkoušet na hostiteli — test/ay8910 umí
// vyrobit WAV.
//
// Registry 14 a 15 nejsou zvuk, ale I/O brány. Na MSX je port A vstup
// joysticku a BIOS ho čte; dokud joystick není, musí číst 0xFF, jinak
// hry vidí zaseknutý směr.
// =====================================================================
#ifndef PICOM8_AY8910_H
#define PICOM8_AY8910_H

#include <stdint.h>

#define AY8910_MSX_CLOCK_HZ 1789772u    // takt procesoru MSX / 2

#ifdef __cplusplus
extern "C" {
#endif

// clock_hz = takt PSG, sample_hz = vzorkovací frekvence mixéru.
void ay8910_init(uint32_t clock_hz, uint32_t sample_hz);
void ay8910_reset(void);

// Core 0: porty stroje.
void    ay8910_write_addr(uint8_t value);
void    ay8910_write_data(uint8_t value);
uint8_t ay8910_read_data(void);

// Core 1: jeden vzorek do mixéru, nejvýš ±6144 (tři kanály naplno).
int16_t ay8910_mix(void);

// Hraje vůbec něco? Mixér podle toho umí utlumit výstup do ticha.
int ay8910_audible(void);

#ifdef __cplusplus
}
#endif

#endif
