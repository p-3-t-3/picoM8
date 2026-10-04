// Raw XIP flash cache for SD ROM images (cartridge + systémová ROM).
#ifndef CART_FLASH_H
#define CART_FLASH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CART_FLASH_SYSTEM_ONDRA 0x52444E4Fu  // "ONDR"

// Vyhrazená flash se dělí na dvě nezávislé přihrádky, aby mohl stroj mít
// zároveň systémovou ROM ze SD a cartridge:
//
//   CART_FLASH_SLOT_CART    od začátku oblasti, zbytek kapacity —
//                           MegaROM MSX1 a dvojice EPROM Ondry
//   CART_FLASH_SLOT_SYSTEM  posledních 36 kB — BIOS MSX1 ze SD
//
// Cartridge si drží začátek oblasti schválně: po přidání systémové
// přihrádky jí zůstala stejná adresa, takže už uložená cartridge ve flash
// platí dál a jen ubyla kapacita.
typedef enum {
    CART_FLASH_SLOT_CART = 0,
    CART_FLASH_SLOT_SYSTEM,
    CART_FLASH_SLOT_COUNT
} cart_flash_slot_t;

// Kolik se vejde do systémové přihrádky (BIOS MSX1 má 32 kB).
#define CART_FLASH_SYSTEM_PAYLOAD 0x8000u

typedef int  (*cart_flash_reader_t)(void *ctx, uint8_t *dst, size_t len);
typedef void (*cart_flash_service_t)(void *ctx);

uint32_t cart_flash_slot_capacity(cart_flash_slot_t slot);
int cart_flash_slot_matches(cart_flash_slot_t slot, uint32_t system_id,
                            const char *name, uint32_t size,
                            uint32_t signature);
int cart_flash_slot_store(cart_flash_slot_t slot, uint32_t system_id,
                          const char *name, uint32_t size, uint32_t signature,
                          cart_flash_reader_t reader, void *reader_ctx,
                          cart_flash_service_t service, void *service_ctx);
const uint8_t *cart_flash_slot_data(cart_flash_slot_t slot);

// Zkratky pro přihrádku cartridge; starší kód je používá dál.
uint32_t cart_flash_capacity(void);
int cart_flash_matches(uint32_t system_id, const char *name,
                       uint32_t size, uint32_t signature);
int cart_flash_store(uint32_t system_id, const char *name,
                     uint32_t size, uint32_t signature,
                     cart_flash_reader_t reader, void *reader_ctx,
                     cart_flash_service_t service, void *service_ctx);
const uint8_t *cart_flash_data(void);

const char *cart_flash_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
