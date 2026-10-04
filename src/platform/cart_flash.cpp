#include "cart_flash.h"

#include <Arduino.h>
#include <string.h>
#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"

#define CART_FLASH_HEADER_SIZE FLASH_SECTOR_SIZE
#define CART_FLASH_MAGIC       0x46434F50u  // "POCF"
#define CART_FLASH_VERSION     1u

#ifndef FS_START
#error "ROM flash cache requires board_build.filesystem_size"
#endif

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t system_id;
    uint32_t name_hash;
    uint32_t file_size;
    uint32_t signature;
    uint32_t reserved[2];
} cart_flash_header_t;

extern uint8_t _EEPROM_start[];

static char last_error[64];

static uint32_t cache_offset(void) {
    return (uint32_t)((uintptr_t)FS_START - (uintptr_t)XIP_BASE);
}

static uint32_t cache_total_capacity(void) {
    return (uint32_t)((uintptr_t)_EEPROM_start - (uintptr_t)FS_START);
}

// The sector-aligned system slot occupies the end of the cache area;
// the cartridge slot starts at the beginning.
static uint32_t system_reserved(void) {
    uint32_t want = CART_FLASH_HEADER_SIZE + CART_FLASH_SYSTEM_PAYLOAD;
    return (want + FLASH_SECTOR_SIZE - 1u) & ~(uint32_t)(FLASH_SECTOR_SIZE - 1u);
}

// Kde systémová přihrádka začíná, měřeno od začátku vyhrazené oblasti.
// flash_range_erase() chce začátek sektoru, takže se zarovnává dolů — a
// protože se od téhle hodnoty odvozuje i kapacita cartridge, nemůže se
// přihrádka po zarovnání zakousnout do jejího konce.
static uint32_t system_slot_offset(void) {
    uint32_t total = cache_total_capacity();
    uint32_t reserved = system_reserved();
    if (total < reserved) return 0;
    return (total - reserved) & ~(uint32_t)(FLASH_SECTOR_SIZE - 1u);
}

// Posun přihrádky od začátku vyhrazené oblasti.
static uint32_t slot_base(cart_flash_slot_t slot) {
    if (slot == CART_FLASH_SLOT_SYSTEM)
        return cache_offset() + system_slot_offset();
    return cache_offset();
}

static const cart_flash_header_t *slot_header(cart_flash_slot_t slot) {
    uintptr_t addr = (uintptr_t)XIP_BASE + slot_base(slot);
    return (const cart_flash_header_t *)addr;
}

static uint32_t fnv1a(const char *text) {
    uint32_t h = 2166136261u;
    for (; text && *text; ++text) {
        h ^= (uint8_t)*text;
        h *= 16777619u;
    }
    return h;
}

static void set_error(const char *message) {
    if (!message) message = "Neznama chyba flash";
    strncpy(last_error, message, sizeof last_error - 1);
    last_error[sizeof last_error - 1] = '\0';
}

static void service_now(cart_flash_service_t service, void *ctx) {
    if (service) service(ctx);
}

static void erase_sector(uint32_t offset) {
    noInterrupts();
    flash_range_erase(offset, FLASH_SECTOR_SIZE);
    interrupts();
}

static void program_page(uint32_t offset,
                         const uint8_t page[FLASH_PAGE_SIZE]) {
    noInterrupts();
    flash_range_program(offset, page, FLASH_PAGE_SIZE);
    interrupts();
}

uint32_t cart_flash_slot_capacity(cart_flash_slot_t slot) {
    uint32_t sys_off = system_slot_offset();

    if (slot == CART_FLASH_SLOT_SYSTEM)
        return sys_off ? CART_FLASH_SYSTEM_PAYLOAD : 0;

    // Cartridge má vše před systémovou přihrádkou, bez vlastní hlavičky.
    return sys_off > CART_FLASH_HEADER_SIZE
               ? sys_off - CART_FLASH_HEADER_SIZE
               : 0;
}

uint32_t cart_flash_capacity(void) {
    return cart_flash_slot_capacity(CART_FLASH_SLOT_CART);
}

int cart_flash_slot_matches(cart_flash_slot_t slot, uint32_t system_id,
                            const char *name, uint32_t size,
                            uint32_t signature) {
    if (!cart_flash_slot_capacity(slot)) return 0;
    const cart_flash_header_t *h = slot_header(slot);
    return h->magic == CART_FLASH_MAGIC &&
           h->version == CART_FLASH_VERSION &&
           h->system_id == system_id &&
           h->name_hash == fnv1a(name) &&
           h->file_size == size &&
           h->signature == signature;
}

int cart_flash_matches(uint32_t system_id, const char *name,
                       uint32_t size, uint32_t signature) {
    return cart_flash_slot_matches(CART_FLASH_SLOT_CART, system_id, name,
                                   size, signature);
}

int cart_flash_slot_store(cart_flash_slot_t slot, uint32_t system_id,
                          const char *name, uint32_t size, uint32_t signature,
                          cart_flash_reader_t reader, void *reader_ctx,
                          cart_flash_service_t service, void *service_ctx) {
    if (!reader || !size || size > cart_flash_slot_capacity(slot)) {
        set_error("Nepodporovana velikost ROM");
        return 0;
    }

    uint32_t total = CART_FLASH_HEADER_SIZE + size;
    uint32_t erase_len = (total + FLASH_SECTOR_SIZE - 1u) &
                         ~(uint32_t)(FLASH_SECTOR_SIZE - 1u);
    uint32_t base = slot_base(slot);

    service_now(service, service_ctx);

    noInterrupts();
    rp2040.idleOtherCore();
    interrupts();

    for (uint32_t pos = 0; pos < erase_len; pos += FLASH_SECTOR_SIZE) {
        service_now(service, service_ctx);
        erase_sector(base + pos);
        service_now(service, service_ctx);
    }

    alignas(4) uint8_t page[FLASH_PAGE_SIZE];
    uint32_t written = 0;
    while (written < size) {
        memset(page, 0xff, sizeof page);
        size_t want = size - written;
        if (want > sizeof page) want = sizeof page;
        int got = reader(reader_ctx, page, want);
        if (got != (int)want) {
            noInterrupts();
            rp2040.resumeOtherCore();
            interrupts();
            set_error("Chyba pri cteni ROM");
            return 0;
        }
        program_page(base + CART_FLASH_HEADER_SIZE + written, page);
        written += (uint32_t)want;
        service_now(service, service_ctx);
    }

    memset(page, 0xff, sizeof page);
    cart_flash_header_t h = {};
    h.magic = CART_FLASH_MAGIC;
    h.version = CART_FLASH_VERSION;
    h.system_id = system_id;
    h.name_hash = fnv1a(name);
    h.file_size = size;
    h.signature = signature;
    memcpy(page, &h, sizeof h);
    program_page(base, page);

    noInterrupts();
    rp2040.resumeOtherCore();
    interrupts();
    service_now(service, service_ctx);
    last_error[0] = '\0';
    return 1;
}

int cart_flash_store(uint32_t system_id, const char *name,
                     uint32_t size, uint32_t signature,
                     cart_flash_reader_t reader, void *reader_ctx,
                     cart_flash_service_t service, void *service_ctx) {
    return cart_flash_slot_store(CART_FLASH_SLOT_CART, system_id, name, size,
                                 signature, reader, reader_ctx,
                                 service, service_ctx);
}

const uint8_t *cart_flash_slot_data(cart_flash_slot_t slot) {
    uintptr_t addr = (uintptr_t)XIP_BASE + slot_base(slot) +
                     CART_FLASH_HEADER_SIZE;
    return (const uint8_t *)addr;
}

const uint8_t *cart_flash_data(void) {
    return cart_flash_slot_data(CART_FLASH_SLOT_CART);
}

const char *cart_flash_last_error(void) { return last_error; }
