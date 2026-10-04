// cart_flash.h on the Pi: the "flash cache" is plain RAM.
//
// On the RP2040 a large MSX MegaROM does not fit into SRAM. Ondra EPROM
// pairs are much smaller (at most 16 kB), but use the same XIP cache to
// avoid reserving scarce SRAM for replaceable ROM data. The Pi has hundreds
// of megabytes, so each image goes into a heap buffer that lives until the
// next restart. The interface (and the streaming reader with its service
// callback) stays the same so the machines' storage code runs unchanged.
extern "C" {
#include "cart_flash.h"
}

#include <circle/alloc.h>
#include <circle/util.h>

// Largest MSX MegaROMs are 2 MiB; leave plenty of headroom. The system
// slot holds an MSX BIOS or SORD monitor independently of the cartridge.
#define CART_RAM_CAPACITY (16u * 1024u * 1024u)
#define CART_RAM_CHUNK    4096u

typedef struct {
    uint8_t *data;
    uint32_t capacity_used;
    uint32_t system;
    uint32_t size;
    uint32_t signature;
    char name[64];
} ram_slot_t;

static ram_slot_t slots[CART_FLASH_SLOT_COUNT];
static char last_error[64];

static void set_error(const char *message) {
    strncpy(last_error, message, sizeof last_error - 1);
    last_error[sizeof last_error - 1] = '\0';
}

static int slot_valid(cart_flash_slot_t slot) {
    return slot >= CART_FLASH_SLOT_CART && slot < CART_FLASH_SLOT_COUNT;
}

uint32_t cart_flash_slot_capacity(cart_flash_slot_t slot) {
    if (slot == CART_FLASH_SLOT_CART) return CART_RAM_CAPACITY;
    if (slot == CART_FLASH_SLOT_SYSTEM) return CART_FLASH_SYSTEM_PAYLOAD;
    return 0;
}

uint32_t cart_flash_capacity(void) {
    return cart_flash_slot_capacity(CART_FLASH_SLOT_CART);
}

int cart_flash_slot_matches(cart_flash_slot_t slot, uint32_t system_id,
                            const char *name, uint32_t size,
                            uint32_t signature) {
    if (!slot_valid(slot)) return 0;
    const ram_slot_t *s = &slots[slot];
    return s->data && s->system == system_id && s->size == size &&
           s->signature == signature && name &&
           strncmp(s->name, name, sizeof s->name - 1) == 0;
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
    if (!slot_valid(slot) || !reader || !size ||
        size > cart_flash_slot_capacity(slot)) {
        set_error("Nepodporovana velikost ROM");
        return 0;
    }

    ram_slot_t *s = &slots[slot];
    if (!s->data || s->capacity_used < size) {
        free(s->data);
        s->data = (uint8_t *)malloc(size);
        s->capacity_used = s->data ? size : 0;
        if (!s->data) {
            set_error("Malo RAM pro ROM");
            return 0;
        }
    }
    s->system = 0;                    // invalid until fully read

    uint32_t done = 0;
    while (done < size) {
        uint32_t want = size - done;
        if (want > CART_RAM_CHUNK) want = CART_RAM_CHUNK;
        int got = reader(reader_ctx, s->data + done, want);
        if (got != (int)want) {
            set_error("Chyba pri cteni ROM");
            return 0;
        }
        done += want;
        if (service) service(service_ctx);
    }

    s->system = system_id;
    s->size = size;
    s->signature = signature;
    strncpy(s->name, name ? name : "", sizeof s->name - 1);
    s->name[sizeof s->name - 1] = '\0';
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
    return slot_valid(slot) ? slots[slot].data : NULL;
}

const uint8_t *cart_flash_data(void) {
    return cart_flash_slot_data(CART_FLASH_SLOT_CART);
}

const char *cart_flash_last_error(void) { return last_error; }
