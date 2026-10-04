#include "msx1_cartridge.h"
#include <stddef.h>
#include <string.h>

typedef struct {
    const uint8_t *rom;
    uint32_t size;
    msx_cart_mapper_t mapper;
    uint16_t bank[4];
    uint16_t bank_count;
    uint16_t normal_base;
    uint32_t normal_top;
    uint8_t normal_mirrored;
    uint8_t scc_selected;
    uint8_t scc_regs[256];
} msx_cart_state_t;

static msx_cart_state_t cart;

static uint16_t read16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static int ascii_ieq_n(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned ca = (unsigned char)a[i];
        unsigned cb = (unsigned char)b[i];
        if (ca >= 'a' && ca <= 'z') ca -= 'a' - 'A';
        if (cb >= 'a' && cb <= 'z') cb -= 'a' - 'A';
        if (ca != cb) return 0;
    }
    return 1;
}

static int has_hint(const char *name, const char *hint) {
    if (!name || !hint) return 0;
    size_t n = strlen(hint);
    for (const char *p = name; *p; ++p) {
        if (*p == '[' && strlen(p + 1) > n &&
            ascii_ieq_n(p + 1, hint, n) && p[1 + n] == ']')
            return 1;
    }
    return 0;
}

msx_cart_mapper_t msx_cart_mapper_hint(const char *filename) {
    if (has_hint(filename, "KONAMISCC") || has_hint(filename, "K5"))
        return MSX_CART_KONAMI_SCC;
    if (has_hint(filename, "KONAMI") || has_hint(filename, "K4"))
        return MSX_CART_KONAMI;
    if (has_hint(filename, "ASCII16")) return MSX_CART_ASCII16;
    if (has_hint(filename, "ASCII8"))  return MSX_CART_ASCII8;
    if (has_hint(filename, "NORMAL"))  return MSX_CART_NORMAL;
    return MSX_CART_AUTO;
}

const char *msx_cart_mapper_name(msx_cart_mapper_t mapper) {
    switch (mapper) {
        case MSX_CART_NORMAL:     return "Normal";
        case MSX_CART_ASCII8:     return "ASCII8";
        case MSX_CART_ASCII16:    return "ASCII16";
        case MSX_CART_KONAMI:     return "Konami";
        case MSX_CART_KONAMI_SCC: return "KonamiSCC";
        default:                  return "Auto";
    }
}

// Detekce mapperu. Nejdřív se hledají zápisy PŘESNĚ na adresy registrů
// (0x32 = LD (nn),A). Každý mapper má svou sadu a vyhrává ten, jehož sadu
// ROM pokryje celou; při shodě ten s víc registry. Skóre podle rozsahů
// (níž) je záložní cesta, protože v grafických datech se bajt 0x32 potká
// s čímkoli a může způsobit falešnou detekci mapperu.
typedef struct {
    msx_cart_mapper_t mapper;
    uint16_t reg[4];
    uint8_t count;
} mapper_regs_t;

static const mapper_regs_t mapper_regs[] = {
    { MSX_CART_ASCII8,     { 0x6000, 0x6800, 0x7000, 0x7800 }, 4 },
    { MSX_CART_KONAMI_SCC, { 0x5000, 0x7000, 0x9000, 0xb000 }, 4 },
    { MSX_CART_KONAMI,     { 0x6000, 0x8000, 0xa000, 0 },      3 },
    { MSX_CART_ASCII16,    { 0x6000, 0x7000, 0, 0 },           2 },
};

static msx_cart_mapper_t detect_by_registers(const uint8_t *rom,
                                             uint32_t size) {
    unsigned hits[sizeof mapper_regs / sizeof mapper_regs[0]][4] = {{0}};

    for (uint32_t i = 0; i + 2 < size; ++i) {
        if (rom[i] != 0x32) continue;
        uint16_t a = read16(&rom[i + 1]);
        for (unsigned m = 0; m < sizeof mapper_regs / sizeof mapper_regs[0]; ++m)
            for (unsigned r = 0; r < mapper_regs[m].count; ++r)
                if (mapper_regs[m].reg[r] == a) ++hits[m][r];
    }

    msx_cart_mapper_t best = MSX_CART_AUTO;
    unsigned best_covered = 0, best_total = 0, best_regs = 0;
    for (unsigned m = 0; m < sizeof mapper_regs / sizeof mapper_regs[0]; ++m) {
        unsigned covered = 0, total = 0;
        for (unsigned r = 0; r < mapper_regs[m].count; ++r) {
            if (hits[m][r]) ++covered;
            total += hits[m][r];
        }
        if (!covered) continue;

        int full = covered == mapper_regs[m].count;
        int best_full = best_covered == best_regs && best_regs;
        // Celá sada bije neúplnou; mezi celými vyhrává ta delší.
        if ((full && !best_full) ||
            (full == best_full && (covered > best_covered ||
                                   (covered == best_covered &&
                                    (mapper_regs[m].count > best_regs ||
                                     (mapper_regs[m].count == best_regs &&
                                      total > best_total)))))) {
            best = mapper_regs[m].mapper;
            best_covered = covered;
            best_total = total;
            best_regs = mapper_regs[m].count;
        }
    }
    return best;
}

msx_cart_mapper_t msx_cart_detect(const uint8_t *rom, uint32_t size) {
    if (!rom || size < 128) return MSX_CART_AUTO;
    if (size <= 0x10000) return MSX_CART_NORMAL;

    msx_cart_mapper_t by_regs = detect_by_registers(rom, size);
    if (by_regs != MSX_CART_AUTO) return by_regs;

    int ascii8 = 0, ascii16 = 0, konami = 0, scc = 0;
    for (uint32_t i = 0; i + 2 < size; ++i) {
        if (rom[i] != 0x32) continue;             // LD (nn),A
        uint16_t a = read16(&rom[i + 1]);

        if ((a >= 0x5000 && a < 0x5800) ||
            (a >= 0x9000 && a < 0x9800) ||
            (a >= 0xb000 && a < 0xb800)) scc += 5;

        if (a >= 0x6000 && a < 0x6800) {
            ascii8 += 1; ascii16 += 2; konami += 1;
        } else if (a >= 0x6800 && a < 0x7000) {
            ascii8 += 5; konami += 1;
        } else if (a >= 0x7000 && a < 0x7800) {
            ascii8 += 1; ascii16 += 2; konami += 1; scc += 1;
        } else if (a >= 0x7800 && a < 0x8000) {
            ascii8 += 5; konami += 1;
        }

        // Konami4 software píše 8000h a A000h; rozsahy 9000h/B000h patří
        // jen SCC, proto se sem nepočítají.
        if ((a >= 0x8000 && a < 0x9000) ||
            (a >= 0xa000 && a < 0xb000)) konami += 5;
    }

    if (scc > konami && scc > ascii8 && scc > ascii16)
        return MSX_CART_KONAMI_SCC;
    if (konami > ascii8 && konami > ascii16)
        return MSX_CART_KONAMI;
    if (ascii16 > ascii8)
        return MSX_CART_ASCII16;
    // Stejně konzervativní výchozí volba jako ve WebMSX.
    return MSX_CART_ASCII8;
}

static int header_handler_info(uint32_t pos, int *handler_page,
                               int *basic_page) {
    if (pos + 10 > cart.size || cart.rom[pos] != 'A' || cart.rom[pos + 1] != 'B')
        return 0;

    uint16_t lowest = 0xffff;
    uint16_t basic = 0xffff;
    for (uint32_t off = 2; off <= 8; off += 2) {
        uint16_t h = read16(cart.rom + pos + off);
        if (!h) continue;
        if (h < lowest) lowest = h;
        if (off == 8 && h < basic) basic = h;
    }
    if (lowest == 0xffff) return 0;
    *handler_page = lowest >> 14;
    *basic_page = basic == 0xffff ? -1 : basic >> 14;
    return 1;
}

static void setup_normal(void) {
    unsigned starting_page = 0;
    int mirrored = cart.size <= 0x8000;

    if (cart.size > 0x8000) {
        starting_page = 0;
    } else {
        int handler_page = -1, basic_page = -1;
        uint32_t header_pos;
        for (header_pos = 0; header_pos < cart.size; header_pos += 0x4000)
            if (header_handler_info(header_pos, &handler_page, &basic_page))
                break;

        if (handler_page < 0) {
            starting_page = 1;
        } else if (cart.size > 0x4000) {
            if (header_pos == 0)
                starting_page = handler_page == 3 ? 2 : 1;
            else
                starting_page = handler_page == 0 ? 0 : 1;
        } else {
            starting_page = handler_page == 2 ? 2 : 1;
            if (starting_page == 2 && basic_page == 2) mirrored = 0;
            else mirrored = 1;
        }
        if (cart.size > 0x4000) mirrored = 1;
    }

    cart.normal_base = (uint16_t)(starting_page << 14);
    cart.normal_top = (uint32_t)cart.normal_base + cart.size;
    if (cart.normal_top > 0x10000) cart.normal_top = 0x10000;
    cart.normal_mirrored = (uint8_t)mirrored;
}

int msx_cart_mount(const uint8_t *rom, uint32_t size,
                   msx_cart_mapper_t requested) {
    msx_cart_unmount();
    if (!rom || size < 128) return 0;

    msx_cart_mapper_t mapper = requested == MSX_CART_AUTO
                                   ? msx_cart_detect(rom, size)
                                   : requested;
    if (mapper == MSX_CART_NORMAL && size > 0x10000)
        mapper = msx_cart_detect(rom, size);

    uint32_t unit = mapper == MSX_CART_ASCII16 ? 0x4000u : 0x2000u;
    if (mapper != MSX_CART_NORMAL && (size < unit || (size % unit)))
        return 0;

    cart.rom = rom;
    cart.size = size;
    cart.mapper = mapper;
    if (mapper == MSX_CART_NORMAL) setup_normal();
    msx_cart_reset();
    return 1;
}

void msx_cart_unmount(void) {
    memset(&cart, 0, sizeof cart);
}

void msx_cart_reset(void) {
    if (!cart.rom) return;
    uint32_t unit = cart.mapper == MSX_CART_ASCII16 ? 0x4000u : 0x2000u;
    cart.bank_count = (uint16_t)(cart.size / unit);
    if (!cart.bank_count) cart.bank_count = 1;
    for (unsigned i = 0; i < 4; ++i)
        cart.bank[i] = (uint16_t)(i % cart.bank_count);
    cart.scc_selected = 0;
    memset(cart.scc_regs, 0, sizeof cart.scc_regs);
}

static uint8_t mapped8_read(uint16_t address) {
    if (address < 0x4000 || address >= 0xc000) return 0xff;
    unsigned window = (address - 0x4000) >> 13;
    uint32_t off = (uint32_t)cart.bank[window] * 0x2000u + (address & 0x1fff);
    return off < cart.size ? cart.rom[off] : 0xff;
}

uint8_t msx_cart_read(uint16_t address) {
    if (!cart.rom) return 0xff;
    if (cart.mapper == MSX_CART_NORMAL) {
        if (address >= cart.normal_base && address < cart.normal_top)
            return cart.rom[address - cart.normal_base];
        if (cart.normal_mirrored)
            return cart.rom[((uint32_t)address + 0x10000u - cart.normal_base) %
                            cart.size];
        return 0xff;
    }
    if (cart.mapper == MSX_CART_ASCII16) {
        if (address < 0x4000 || address >= 0xc000) return 0xff;
        unsigned window = (address - 0x4000) >> 14;
        uint32_t off = (uint32_t)cart.bank[window] * 0x4000u +
                       (address & 0x3fff);
        return off < cart.size ? cart.rom[off] : 0xff;
    }
    if (cart.mapper == MSX_CART_KONAMI_SCC && cart.scc_selected &&
        address >= 0x9800 && address < 0xa000)
        return cart.scc_regs[address & 0xff];
    return mapped8_read(address);
}

static void set_bank(unsigned window, uint8_t value) {
    if (window < 4 && cart.bank_count)
        cart.bank[window] = (uint16_t)(value % cart.bank_count);
}

void msx_cart_write(uint16_t address, uint8_t value) {
    if (!cart.rom) return;
    switch (cart.mapper) {
        case MSX_CART_ASCII8:
            if (address >= 0x6000 && address < 0x8000)
                set_bank((address - 0x6000) >> 11, value);
            break;
        case MSX_CART_ASCII16:
            if (address >= 0x6000 && address < 0x6800) set_bank(0, value);
            else if (address >= 0x7000 && address < 0x7800) set_bank(1, value);
            break;
        case MSX_CART_KONAMI:
            if (address >= 0x6000 && address < 0x8000) set_bank(1, value);
            else if (address >= 0x8000 && address < 0xa000) set_bank(2, value);
            else if (address >= 0xa000 && address < 0xc000) set_bank(3, value);
            break;
        case MSX_CART_KONAMI_SCC:
            if (address >= 0x5000 && address < 0x5800) set_bank(0, value);
            else if (address >= 0x7000 && address < 0x7800) set_bank(1, value);
            else if (address >= 0x9000 && address < 0x9800) {
                set_bank(2, value);
                cart.scc_selected = (uint8_t)((value & 0x3f) == 0x3f);
            } else if (cart.scc_selected && address >= 0x9800 && address < 0xa000) {
                cart.scc_regs[address & 0xff] = value; // register storage only; no audio yet
            } else if (address >= 0xb000 && address < 0xb800) {
                set_bank(3, value);
            }
            break;
        default:
            break;
    }
}

int msx_cart_present(void) { return cart.rom != NULL; }
uint32_t msx_cart_size(void) { return cart.size; }
msx_cart_mapper_t msx_cart_mapper(void) { return cart.mapper; }
