// Arduino.h for Circle: just what platform/sd_files.cpp needs to set up the
// RP2040 SPI bus. The Pi reads its own SD slot over EMMC, so all of it is
// a no-op.
#ifndef RASPIM8_COMPAT_ARDUINO_H
#define RASPIM8_COMPAT_ARDUINO_H

#include <stdint.h>

#define OUTPUT 1
#define HIGH 1
#define LOW 0

static inline void pinMode(int pin, int mode) { (void)pin; (void)mode; }
static inline void digitalWrite(int pin, int value) { (void)pin; (void)value; }

#endif
