#include "pmd85.h"
#include "pmd85_module.h"
#include "pmd85_tape.h"
#include "../../core/machine.h"
#include "../../core/hot_sections.h"
#include "../../cpu/i8080/i8080_adapter.h"
#include "../../platform/emulation_profile.h"

#include <string.h>
#include <stdlib.h>

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
#define PMD85_AUDIO_RESET() sn76489_pmd85_reset()
#define PMD85_AUDIO_SET_BITS(bits) sn76489_pmd85_set_bits(bits)
#define PMD85_AUDIO_ADVANCE(tstates) sn76489_pmd85_clock(tstates)
#else
#define PMD85_AUDIO_RESET() ((void)0)
#define PMD85_AUDIO_SET_BITS(bits) ((void)(bits))
#define PMD85_AUDIO_ADVANCE(tstates) ((void)(tstates))
#endif

extern const uint8_t pmd85_monit1_rom[];
extern const int pmd85_monit1_rom_len;
extern const uint8_t pmd85_mato_rom[];
extern const int pmd85_mato_rom_len;

// The built-in 85-1 monitor stays in flash. SD images own only their actual
// 4/8 KB size, avoiding a permanent 8 KB SRAM reservation on the Pico.
static const uint8_t *monitor_rom = pmd85_monit1_rom;
static uint8_t *owned_monitor;
static uint32_t monitor_size = PMD85_MONITOR_SIZE;

static const pmd85_variant_t *active_variant;
static uint8_t is_mato;             // active_variant is Mato (hot-path flag)
static uint8_t reset_shadow;
static uint8_t monitor_changed;

static uint8_t pio_a;
static uint8_t pio_b;
static uint8_t pio_c;
static uint8_t pio_cwr;
static uint8_t pio_sound_bits;

// 8255 ROM modulu (F8–FB) a stránkovací registr MEGAmodulu (6Fh).
// Obraz modulu čte pmd85_module.cpp ze SD.
static uint8_t module_b;
static uint8_t module_c;
static uint8_t module_cwr;
static uint8_t module_page;

// Precomputed 4 KB read map: RAM, monitor or NULL (open bus 0xFF). Paging
// changes only on PIO writes and reset, so each CPU read is one lookup
// instead of re-decoding the variant, shadow and PC paging bits.
static const uint8_t *read_map[16];
static uint8_t write_all_ram;
static int read_map_key = -1;

static void rebuild_read_map(void);

int pmd85_has_builtin_monitor(pmd85_variant_id_t id) {
    return id == PMD85_VARIANT_1 || id == PMD85_VARIANT_MATO;
}

const char *pmd85_builtin_monitor_name(pmd85_variant_id_t id) {
    return id == PMD85_VARIANT_MATO ? "vestavěný BASIC-G" : "vestavěný MONIT 1";
}

int pmd85_load_builtin_monitor(pmd85_variant_id_t id) {
    if (!pmd85_has_builtin_monitor(id)) return 0;
    free(owned_monitor);
    owned_monitor = NULL;
    if (id == PMD85_VARIANT_MATO) {
        monitor_rom = pmd85_mato_rom;
        monitor_size = (uint32_t)pmd85_mato_rom_len;
    } else {
        monitor_rom = pmd85_monit1_rom;
        monitor_size = (uint32_t)pmd85_monit1_rom_len;
    }
    monitor_changed = 1;
    read_map_key = -1;
    if (active_variant) rebuild_read_map();
    return 1;
}

void pmd85_take_monitor(uint8_t *data, uint32_t len) {
    free(owned_monitor);
    owned_monitor = data;
    monitor_rom = data;
    monitor_size = len;
    monitor_changed = 1;
    read_map_key = -1;
    if (active_variant) rebuild_read_map();
}

int pmd85_load_monitor(const uint8_t *data, uint32_t len) {
    if (!data || (len != 0x1000u && len != 0x2000u && len != PMD85_MATO_ROM_SIZE))
        return 0;
    uint8_t *image = (uint8_t *)malloc(len);
    if (!image) return 0;
    memcpy(image, data, len);
    pmd85_take_monitor(image, len);
    return 1;
}

// Monitor images are exactly 4, 8 or 16 KB, so a 4 KB page is either wholly
// inside the image or wholly beyond it (open bus).
static const uint8_t *monitor_page(uint32_t offset) {
    return offset + 0x1000u <= monitor_size ? monitor_rom + offset : NULL;
}

static const uint8_t *ram_page(unsigned page) {
    return machine_ram + ((uint32_t)page << 12);
}

static const uint8_t *decode_page(unsigned page, uint8_t paging) {
    const uint32_t addr = (uint32_t)page << 12;
    if (active_variant->id == PMD85_VARIANT_MATO) {
        // ROM at 8000-BFFF; after reset it also shows from 0000h (twice up
        // to 7FFFh) until the CPU first runs above 7FFFh.
        if (addr >= 0x8000u && addr < 0xc000u) return monitor_page(addr - 0x8000u);
        if (reset_shadow && addr < 0x8000u) return monitor_page(addr & 0x3fffu);
        return ram_page(page);
    }
    if (active_variant->id == PMD85_VARIANT_3) {
        if (paging & 0x20u) return monitor_page(addr & 0x1fffu);
        if ((paging & 0x10u) && addr >= 0xe000u)
            return monitor_page(addr - 0xe000u);
        return ram_page(page);
    }
    if (reset_shadow && addr < 0x4000u)
        return (page == 0 || page == 2) ? monitor_page(0) : NULL;

    if (addr < 0x8000u) return ram_page(page);
    if (active_variant->all_ram && !(paging & 0x10u)) return ram_page(page);
    if (addr < 0x9000u) return monitor_page(0);
    if (addr < 0xa000u) return active_variant->all_ram ? ram_page(page) : NULL;
    if (addr < 0xb000u) return monitor_page(0);
    if (addr < 0xc000u) return active_variant->all_ram ? ram_page(page) : NULL;
    return ram_page(page);
}

// Paging changes rarely, so the decoding stays in flash, outside the 8080
// SRAM overlay; PIO writes only compare the key.
static __attribute__((noinline)) void fill_read_map(uint8_t paging) {
    for (unsigned page = 0; page < 16; ++page)
        read_map[page] = decode_page(page, paging);
}

static void rebuild_read_map(void) {
    // Input-configured PC high pins are pulled up, regardless of the latch.
    const uint8_t paging = (pio_cwr & 0x08u) ? 0x30u : (uint8_t)(pio_c & 0x30u);
    const int key = paging | (reset_shadow ? 0x100 : 0);
    if (key == read_map_key) return;
    read_map_key = key;
    fill_read_map(paging);
}

static void update_sound_bits(void) {
    // Mato drives its buzzer straight from PC1 (bit 3 = speaker level);
    // PMD 85 gates its 1 kHz and 4 kHz tones with PC0 and PC1.
    uint8_t bits = is_mato ? (uint8_t)((pio_c & 2u) << 2) : (uint8_t)(pio_c & 7u);
    if (bits == pio_sound_bits) return;
    pio_sound_bits = bits;
    PMD85_AUDIO_SET_BITS(bits);
}

static uint8_t PICOM8_I8080_FUNC(mem_read)(uint16_t addr) {
    const uint8_t *page = read_map[addr >> 12];
    return page ? page[addr & 0x0fffu] : 0xffu;
}

static void PICOM8_I8080_FUNC(mem_write)(uint16_t addr, uint8_t value) {
    if (write_all_ram || addr < 0x8000u || addr >= PMD85_VRAM_START)
        machine_ram[addr] = value;
}

static void pio_write(uint8_t reg, uint8_t value) {
    if (!is_mato) reset_shadow = 0;

    switch (reg & 3u) {
    case 0: pio_a = value; break;
    case 1: pio_b = value; break;
    case 2: pio_c = value; break;
    default:
        if (value & 0x80u) {
            pio_cwr = value;
            pio_a = 0;
            pio_b = 0;
            pio_c = 0;
        } else {
            uint8_t bit = (uint8_t)((value >> 1) & 7u);
            if (value & 1u) pio_c |= (uint8_t)(1u << bit);
            else pio_c &= (uint8_t)~(1u << bit);
        }
        break;
    }
    rebuild_read_map();
    update_sound_bits();
}

// Mato port C: PC0-PC3 outputs read back, STOP/SHIFT/CNT on PC4-PC6
// (active 0) and the tape on PC7. The monitor's tape routines poll PC7 at
// 8D66h, 8F49h and 8F4Fh; reading it there starts an inserted tape.
static uint8_t mato_port_c(void) {
    const uint16_t at = (uint16_t)(i8080_pc() - 2u);
    const int loader = at == 0x8d66u || at == 0x8f49u || at == 0x8f4fu;
    return (uint8_t)((pio_c & 0x0fu) | mato_keyboard_read_c() |
                     (pmd85_tape_mato_read(loader, machine_ram[0xc07cu]) ? 0x80u : 0u));
}

// Out of line: kept in flash, outside the 8080 SRAM overlay.
static __attribute__((noinline)) uint8_t mato_pio_read(uint8_t reg) {
    switch (reg & 3u) {
    case 0: return pio_a;
    case 1: return mato_keyboard_read_b(pio_a);
    case 2: return mato_port_c();
    default: return 0xff;
    }
}

static uint8_t pio_read(uint8_t reg) {
    if (is_mato) return mato_pio_read(reg);
    switch (reg & 3u) {
    case 0: return pio_a;
    case 1: return pmd85_keyboard_read_b((uint8_t)(pio_a & 0x0fu));
    case 2:
        return active_variant->all_ram && (pio_cwr & 0x08u)
             ? (uint8_t)(pio_c | 0x30u) : pio_c;
    default: return pio_cwr;
    }
}

// Keyboard LEDs on system PIO port C, lit at 1: PC2 (bit 0, shared with the
// speaker level) and PC3 (bit 1). MAME drives the same pins on PMD 85/Mato.
// On Mato the monitor toggles PC2 together with the PC1 buzzer.
uint8_t pmd85_led_state(void) {
    return (uint8_t)((pio_c >> 2) & 3u);
}

static void module_write(uint8_t reg, uint8_t value) {
    switch (reg & 3u) {
    case 1: module_b = value; break;
    case 2: module_c = value; break;
    case 3: module_cwr = value; break;
    default: break;
    }
}

static uint8_t module_read(uint8_t reg) {
    switch (reg & 3u) {
    case 0: {
        uint16_t addr = (uint16_t)(module_b | ((uint16_t)module_c << 8));
        if (addr & 0x8000u) return 0xff;        // mimo 32 kB okno stránky
        return pmd85_module_byte((uint32_t)module_page * PMD85_MODULE_PAGE +
                                 addr);
    }
    case 1: return module_b;
    case 2: return module_c;
    default: return module_cwr;
    }
}

static uint8_t PICOM8_I8080_FUNC(io_read)(uint16_t port) {
    uint8_t p = (uint8_t)port;
    // A7/A3/A2 select the system PIO; BASIC also uses the 84..87 aliases.
    if ((p & 0x8cu) == 0x84u) return pio_read((uint8_t)(p & 3u));
    if ((p & 0x8cu) == 0x88u) return module_read((uint8_t)(p & 3u));
    if ((p & 0xfcu) == 0x1cu && !is_mato)
        return pmd85_tape_io_read(p);   // 8251, including aliases
    return 0xff;
}

static void PICOM8_I8080_FUNC(io_write)(uint16_t port, uint8_t value) {
    uint8_t p = (uint8_t)port;
    if ((p & 0x8cu) == 0x84u) {
        pio_write((uint8_t)(p & 3u), value);
    } else if ((p & 0x8cu) == 0x88u) {
        module_write((uint8_t)(p & 3u), value);
    } else if (p == 0x6fu) {
        module_page = value;                    // MEGAmodul: výběr stránky
    } else if ((p & 0xfcu) == 0x1cu && !is_mato) {
        pmd85_tape_io_write(p, value);
    }
}

static const cpu_bus_t pmd85_cpu_bus = {
    .mem_read = mem_read,
    .mem_write = mem_write,
    .io_read = io_read,
    .io_write = io_write,
};

void pmd85_bus_reset(int clear_ram) {
    const pmd85_variant_t *variant = pmd85_current_variant();
    if (monitor_changed || active_variant != variant) clear_ram = 1;
    monitor_changed = 0;
    if (active_variant != variant)
        pmd85_video_mode_set((int)variant->video_mode);
    active_variant = variant;
    if (clear_ram)
        memset(machine_ram, 0, PMD85_RAM_SIZE);
    reset_shadow = 1;
    const int mato = is_mato = active_variant->id == PMD85_VARIANT_MATO;
    pio_a = mato ? 0 : 0xff;
    pio_b = mato ? 0 : 0xff;
    pio_c = mato ? 0 : 0xff;
    pio_cwr = 0x9b;
    module_b = 0;
    module_c = 0;
    module_cwr = 0x90;
    module_page = 0;                            // RESET nuluje stránku
    pio_sound_bits = mato ? (uint8_t)((pio_c & 2u) << 2) : (uint8_t)(pio_c & 7u);
    write_all_ram = active_variant->all_ram;
    read_map_key = -1;
    rebuild_read_map();
    if (mato) mato_keyboard_reset();
    else pmd85_keyboard_reset();
    pmd85_tape_reset(mato ? PMD85_TAPE_MATO
                     : active_variant->id == PMD85_VARIANT_1 ? PMD85_TAPE_USART
                     : PMD85_TAPE_DSR);
    PMD85_AUDIO_RESET();
    cpu_reset();
}

// Monitor a modul připraví předem prepare() na Core 1 (vestavěný monitor
// nebo soubory ze SD); tady se už jen naváže sběrnice a resetuje.
void pmd85_bus_init(const pmd85_variant_t *variant) {
    pmd85_select_variant(variant ? variant->id : PMD85_VARIANT_1);
    active_variant = pmd85_current_variant();
    pmd85_video_mode_set((int)active_variant->video_mode);
    cpu_bind_bus(&pmd85_cpu_bus);
    if (active_variant->id == PMD85_VARIANT_MATO) {
        // Key positions come from the built-in ROM's decoding table.
        mato_keyboard_init(pmd85_mato_rom);
        i8080_set_cycle_adjust(mato_cycle_adjust());
    }
    pmd85_bus_reset(1);
}

int pmd85_bus_rom_mirrored(void) { return reset_shadow; }

void pmd85_bus_end_rom_mirror(void) {
    reset_shadow = 0;
    rebuild_read_map();
}

void PICOM8_I8080_FUNC(pmd85_bus_advance)(uint32_t tstates) {
    emuprof_phase(EMUPROF_AUDIO);
    PMD85_AUDIO_ADVANCE(tstates);
    emuprof_phase(EMUPROF_DEVICES);
    pmd85_tape_advance(tstates);
}

uint8_t *pmd85_ram(void) { return machine_ram; }

