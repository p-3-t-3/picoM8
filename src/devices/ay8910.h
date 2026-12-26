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
// Registers 14/15 are I/O ports. The machine supplies port A's input;
// without a reader it floats high (0xFF).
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

// Core 0: wire port A's external input. The reader receives port B's pins
// for machines that use them to select the input device: the output latch
// when R7 bit 7 makes B an output, 0xFF (floating) while it is an input.
// Wiring survives reset; NULL disconnects it. R7 bit 6 selects A's direction.
typedef uint8_t (*ay8910_port_a_reader_t)(uint8_t port_b);
void ay8910_set_port_a_reader(ay8910_port_a_reader_t reader);

// Core 1: jeden vzorek do mixéru, nejvýš ±6144 (tři kanály naplno).
int16_t ay8910_mix(void);

// Hraje vůbec něco? Mixér podle toho umí utlumit výstup do ticha.
int ay8910_audible(void);

#ifdef __cplusplus
}
#endif

#endif
