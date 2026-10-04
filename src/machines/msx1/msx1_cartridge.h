// Cartridge ve slotu 1: prostá ROM a čtyři obvyklé MegaROM mappery.
// ROM data is accessed through a pointer: XIP flash on Pico,
// a RAM buffer on Pi and in host tests.
#ifndef MSX_CARTRIDGE_H
#define MSX_CARTRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MSX_CART_AUTO = 0,
    MSX_CART_NORMAL,
    MSX_CART_ASCII8,
    MSX_CART_ASCII16,
    MSX_CART_KONAMI,
    MSX_CART_KONAMI_SCC
} msx_cart_mapper_t;

// ROM bytes must remain readable for the complete lifetime of the cartridge.
// On Pico they point into the reserved XIP flash cache; host tests can pass a
// normal byte array. requested == AUTO invokes size/code based detection.
int  msx_cart_mount(const uint8_t *rom, uint32_t size,
                    msx_cart_mapper_t requested);
void msx_cart_unmount(void);
void msx_cart_reset(void);

uint8_t msx_cart_read(uint16_t address);
void    msx_cart_write(uint16_t address, uint8_t value);

int               msx_cart_present(void);
uint32_t          msx_cart_size(void);
msx_cart_mapper_t msx_cart_mapper(void);
const char       *msx_cart_mapper_name(msx_cart_mapper_t mapper);

// WebMSX-compatible filename hints, e.g. "Game [KonamiSCC].rom".
// Also accepts [Normal], [ASCII8], [ASCII16], [Konami], [K4] and [K5].
msx_cart_mapper_t msx_cart_mapper_hint(const char *filename);
msx_cart_mapper_t msx_cart_detect(const uint8_t *rom, uint32_t size);

#ifdef __cplusplus
}
#endif

#endif
