#include "sapi1.h"
#include <stdio.h>
#include <string.h>

static const char *const board_names[] = {
    "prázdný", "JPR-1", "AND-1", "REM-1/A", "DSM-1", "RAM-1", "REM-1/B"
};

static int has_zero(const void *data, size_t size) {
    const uint8_t *bytes = (const uint8_t *)data;
    while (size--) if (!*bytes++) return 1;
    return 0;
}

const char *sapi1_board_name(unsigned board) {
    return board < SAPI1_BOARD_COUNT ? board_names[board] : "neplatná";
}

int sapi1_board_present(const sapi1_config_t *c, unsigned board) {
    for (unsigned i = 0; i < SAPI1_SLOTS; ++i)
        if (c->slots[i] == board) return 1;
    return 0;
}

void sapi1_config_preset(sapi1_config_t *c, unsigned preset) {
    memset(c, 0, sizeof *c);
    c->slots[0] = SAPI1_JPR;
    c->slots[1] = SAPI1_AND;
    c->slots[2] = SAPI1_REM_A;
    c->slots[3] = SAPI1_DSM;
    c->ram_kb = 48;
    c->ram_jumpers = 2; /* S1=1, S2=0. */
    c->dsm_base = 0x10;
    for (unsigned i = 0; i < 2; ++i) {
        c->rem[i].ram_kb = 2;
        c->rem[i].ram_window = (uint8_t)(2 + i);
        c->rem[i].enabled[0] = 1;
        c->rem[i].window[1] = 1;
    }
    c->rom[1].source = SAPI1_ROM_BASIC;
    if (preset == SAPI1_ZPS2) {
        c->slots[4] = SAPI1_RAM;
        c->rem[0].ram_kb = 0;
        c->rom[1].source = SAPI1_ROM_MIKOS;
    } else if (preset == SAPI1_MINIMAL) {
        c->slots[2] = SAPI1_EMPTY;
        c->jpr_ram = 1;
        c->rom[0].source = SAPI1_ROM_BASIC_1K;
        c->rom[1].source = SAPI1_ROM_NONE;
    }
}

typedef struct { unsigned lo, hi; uint8_t board; } claim_t;

int sapi1_config_validate(const sapi1_config_t *c, char *error, size_t size) {
    uint8_t seen[SAPI1_BOARD_COUNT] = {0};
    claim_t claims[12];
    unsigned count = 0;
#define FAIL(message) do { snprintf(error, size, "%s", message); return 0; } while (0)
#define CLAIM(first, last, owner) do { \
    claims[count++] = (claim_t){first, last, owner}; \
} while (0)
    if (size) error[0] = 0;
    for (unsigned i = 0; i < SAPI1_SLOTS; ++i) {
        unsigned board = c->slots[i];
        if (board >= SAPI1_BOARD_COUNT) FAIL("Neznámá deska ve slotu");
        if (board && seen[board]++) FAIL("A board occupies two slots");
    }
    if (!seen[SAPI1_JPR]) FAIL("Osaďte procesorovou desku JPR-1");
    if (c->keyboard_consul > 1 || c->jpr_ram > 1 || c->jpr_rom_8k > 1)
        FAIL("Neplatné nastavení JPR-1");
    if (c->ram_kb > 48 || c->ram_jumpers > 3)
        FAIL("Neplatné nastavení RAM-1");
    if (c->dsm_base < 0x10 || c->dsm_base > 0x1c || (c->dsm_base & 3))
        FAIL("DSM-1 base must be 10/14/18/1C");
    for (unsigned i = 0; i < 5; ++i) {
        if (c->rom[i].source > SAPI1_ROM_SD ||
            !has_zero(c->rom[i].path, sizeof c->rom[i].path))
            FAIL("Neplatný výběr ROM");
        if (c->rom[i].source == SAPI1_ROM_SD && !c->rom[i].path[0])
            FAIL("Vyberte soubor ROM");
    }
    CLAIM(0x2400, 0x33ff, SAPI1_JPR);
    int boot_rom = 0;
    if (c->rom[0].source) {
        CLAIM(0, c->jpr_rom_8k ? 0x1fff : 0x0fff, SAPI1_JPR);
        boot_rom = 1;
    }
    if (c->jpr_ram) CLAIM(0x2000, 0x23ff, SAPI1_JPR);
    if (seen[SAPI1_AND]) CLAIM(0x3800, 0x3fff, SAPI1_AND);
    for (unsigned i = 0; i < 2; ++i) {
        const sapi1_rem_config_t *r = &c->rem[i];
        unsigned board = i ? SAPI1_REM_B : SAPI1_REM_A;
        if (r->ram_kb > 8 || r->ram_window > 7 || r->eprom_2716 > 1 ||
            r->window[0] > 7 || r->window[1] > 7 ||
            r->enabled[0] > 1 || r->enabled[1] > 1)
            FAIL("Neplatné nastavení REM-1");
        if (!seen[board]) continue;
        if (r->ram_kb) {
            unsigned base = r->ram_window * 0x2000u;
            CLAIM(base, base + r->ram_kb * 1024u - 1, board);
        }
        for (unsigned row = 0; row < (r->eprom_2716 ? 2u : 1u); ++row) {
            if (!r->enabled[row]) continue;
            unsigned base = r->window[row] * 0x2000u;
            CLAIM(base, base + 0x1fff, board);
            if (!base && c->rom[1 + i * 2 + row].source) boot_rom = 1;
        }
    }
    if (seen[SAPI1_RAM] && c->ram_kb) {
        static const unsigned window_kb[] = {40, 32, 48, 16};
        unsigned kb = c->ram_kb < window_kb[c->ram_jumpers] ?
                      c->ram_kb : window_kb[c->ram_jumpers];
        CLAIM(0x4000, 0x4000 + kb * 1024u - 1, SAPI1_RAM);
    }
    for (unsigned i = 0; i < count; ++i) {
        for (unsigned j = 0; j < i; ++j) {
            if (claims[i].lo > claims[j].hi || claims[j].lo > claims[i].hi)
                continue;
            unsigned lo = claims[i].lo > claims[j].lo ? claims[i].lo : claims[j].lo;
            unsigned hi = claims[i].hi < claims[j].hi ? claims[i].hi : claims[j].hi;
            snprintf(error, size, "%s/%s overlap %04X-%04X",
                     sapi1_board_name(claims[j].board),
                     sapi1_board_name(claims[i].board), lo, hi);
            return 0;
        }
    }
    if (!boot_rom) FAIL("A ROM at 0000 is required to boot");
    return 1;
#undef CLAIM
#undef FAIL
}

static uint32_t checksum(const uint8_t *data, size_t size) {
    uint32_t hash = 2166136261u;
    while (size--) hash = (hash ^ *data++) * 16777619u;
    return hash;
}

size_t sapi1_config_encode(const sapi1_config_t *c, uint8_t *data, size_t capacity) {
    char error[96];
    if (!sapi1_config_validate(c, error, sizeof error) || capacity < 44) return 0;
    memset(data, 0, 16);
    memcpy(data, "SP1CONF", 7);
    data[8] = 1;
    size_t p = 16;
    memcpy(data + p, c->slots, 8); p += 8;
    data[p++] = c->keyboard_consul; data[p++] = c->jpr_ram;
    data[p++] = c->jpr_rom_8k; data[p++] = c->ram_kb;
    data[p++] = c->ram_jumpers; data[p++] = c->dsm_base;
    for (unsigned i = 0; i < 2; ++i) {
        const sapi1_rem_config_t *r = &c->rem[i];
        data[p++] = r->ram_kb; data[p++] = r->ram_window; data[p++] = r->eprom_2716;
        for (unsigned j = 0; j < 2; ++j) { data[p++] = r->enabled[j]; data[p++] = r->window[j]; }
    }
    for (unsigned i = 0; i < 5; ++i) {
        size_t n = strlen(c->rom[i].path);
        if (p + 3 + n > capacity || p + 3 + n > 65535) return 0;
        data[p++] = c->rom[i].source;
        data[p++] = (uint8_t)n; data[p++] = (uint8_t)(n >> 8);
        memcpy(data + p, c->rom[i].path, n); p += n;
    }
    data[10] = (uint8_t)p; data[11] = (uint8_t)(p >> 8);
    uint32_t hash = checksum(data + 16, p - 16);
    for (unsigned i = 0; i < 4; ++i) data[12 + i] = (uint8_t)(hash >> (8 * i));
    return p;
}

int sapi1_config_decode(sapi1_config_t *out, const uint8_t *data, size_t size) {
    if (size < 59 || memcmp(data, "SP1CONF\0", 8) || data[8] != 1 || data[9] ||
        size != (size_t)(data[10] | ((unsigned)data[11] << 8))) return 0;
    uint32_t hash = 0;
    for (unsigned i = 0; i < 4; ++i) hash |= (uint32_t)data[12 + i] << (8 * i);
    if (hash != checksum(data + 16, size - 16)) return 0;
    sapi1_config_t c;
    memset(&c, 0, sizeof c);
    size_t p = 16;
    memcpy(c.slots, data + p, 8); p += 8;
    c.keyboard_consul = data[p++]; c.jpr_ram = data[p++];
    c.jpr_rom_8k = data[p++]; c.ram_kb = data[p++];
    c.ram_jumpers = data[p++]; c.dsm_base = data[p++];
    for (unsigned i = 0; i < 2; ++i) {
        sapi1_rem_config_t *r = &c.rem[i];
        r->ram_kb = data[p++]; r->ram_window = data[p++]; r->eprom_2716 = data[p++];
        for (unsigned j = 0; j < 2; ++j) { r->enabled[j] = data[p++]; r->window[j] = data[p++]; }
    }
    for (unsigned i = 0; i < 5; ++i) {
        if (size - p < 3) return 0;
        c.rom[i].source = data[p++];
        unsigned n = data[p] | ((unsigned)data[p + 1] << 8); p += 2;
        if (n >= sizeof c.rom[i].path || n > size - p || has_zero(data + p, n)) return 0;
        memcpy(c.rom[i].path, data + p, n); p += n;
    }
    char error[96];
    if (p != size || !sapi1_config_validate(&c, error, sizeof error)) return 0;
    *out = c;
    return 1;
}
