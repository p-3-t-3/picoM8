#include "pmd85.h"
#include "pmd85_module.h"
#include "pmd85_tape.h"
#include "../../core/machine.h"
#include "../../cpu/i8080/i8080_adapter.h"

#include <string.h>
#include <stdlib.h>

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
#define PMD85_AUDIO_RESET() sn76489_pmd85_reset()
#define PMD85_AUDIO_SET_BITS(bits) sn76489_pmd85_set_bits(bits)
#define PMD85_AUDIO_ADVANCE(tstates) sn76489_pmd85_advance(tstates)
#else
#define PMD85_AUDIO_RESET() ((void)0)
#define PMD85_AUDIO_SET_BITS(bits) ((void)(bits))
#define PMD85_AUDIO_ADVANCE(tstates) ((void)(tstates))
#endif

extern const uint8_t pmd85_monit1_rom[];
extern const int pmd85_monit1_rom_len;

// The built-in 85-1 monitor stays in flash. SD images own only their actual
// 4/8 KB size, avoiding a permanent 8 KB SRAM reservation on the Pico.
static const uint8_t *monitor_rom = pmd85_monit1_rom;
static uint8_t *owned_monitor;
static uint32_t monitor_size = PMD85_MONITOR_SIZE;

static const pmd85_variant_t *active_variant;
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

void pmd85_load_builtin_monitor(void) {
    free(owned_monitor);
    owned_monitor = NULL;
    monitor_rom = pmd85_monit1_rom;
    monitor_size = (uint32_t)pmd85_monit1_rom_len;
    monitor_changed = 1;
}

void pmd85_take_monitor(uint8_t *data, uint32_t len) {
    free(owned_monitor);
    owned_monitor = data;
    monitor_rom = data;
    monitor_size = len;
    monitor_changed = 1;
}

int pmd85_load_monitor(const uint8_t *data, uint32_t len) {
    if (!data || (len != 0x1000u && len != 0x2000u)) return 0;
    uint8_t *image = (uint8_t *)malloc(len);
    if (!image) return 0;
    memcpy(image, data, len);
    pmd85_take_monitor(image, len);
    return 1;
}

static inline uint8_t monitor_byte(uint16_t offset) {
    return offset < monitor_size ? monitor_rom[offset] : 0xff;
}

static void update_sound_bits(void) {
    uint8_t bits = pio_c & 7u;
    if (bits == pio_sound_bits) return;
    pio_sound_bits = bits;
    PMD85_AUDIO_SET_BITS(bits);
}

static uint8_t mem_read(uint16_t addr) {
    // Input-configured PC high pins are pulled up, regardless of the latch.
    const uint8_t paging = (pio_cwr & 0x08u) ? 0x30u : pio_c;
    if (active_variant->id == PMD85_VARIANT_3) {
        if (paging & 0x20u) return monitor_byte(addr & 0x1fffu);
        if ((paging & 0x10u) && addr >= 0xe000u)
            return monitor_byte(addr - 0xe000u);
        return machine_ram[addr];
    }
    if (reset_shadow && addr < 0x4000u) {
        uint8_t block = (uint8_t)((addr >> 12) & 0x0f);
        if (block == 0 || block == 2)
            return monitor_byte(addr & 0x0fffu);
        return 0xff;
    }

    if (addr < 0x8000u) return machine_ram[addr];
    if (active_variant->all_ram && !(paging & 0x10u)) return machine_ram[addr];
    if (addr < 0x9000u) return monitor_byte(addr & 0x0fffu);
    if (addr < 0xa000u) return active_variant->all_ram ? machine_ram[addr] : 0xff;
    if (addr < 0xb000u) return monitor_byte(addr & 0x0fffu);
    if (addr < 0xc000u) return active_variant->all_ram ? machine_ram[addr] : 0xff;
    return machine_ram[addr];
}

static void mem_write(uint16_t addr, uint8_t value) {
    if (active_variant->all_ram || addr < 0x8000u || addr >= PMD85_VRAM_START)
        machine_ram[addr] = value;
}

static void pio_write(uint8_t reg, uint8_t value) {
    reset_shadow = 0;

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
    update_sound_bits();
}

static uint8_t pio_read(uint8_t reg) {
    switch (reg & 3u) {
    case 0: return pio_a;
    case 1: return pmd85_keyboard_read_b((uint8_t)(pio_a & 0x0fu));
    case 2:
        return active_variant->all_ram && (pio_cwr & 0x08u)
             ? (uint8_t)(pio_c | 0x30u) : pio_c;
    default: return pio_cwr;
    }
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

static uint8_t io_read(uint16_t port) {
    uint8_t p = (uint8_t)port;
    // A7/A3/A2 select the system PIO; BASIC also uses the 84..87 aliases.
    if ((p & 0x8cu) == 0x84u) return pio_read((uint8_t)(p & 3u));
    if ((p & 0x8cu) == 0x88u) return module_read((uint8_t)(p & 3u));
    if ((p & 0xfcu) == 0x1cu) return pmd85_tape_io_read(p);   // 8251, including aliases
    return 0xff;
}

static void io_write(uint16_t port, uint8_t value) {
    uint8_t p = (uint8_t)port;
    if ((p & 0x8cu) == 0x84u) {
        pio_write((uint8_t)(p & 3u), value);
    } else if ((p & 0x8cu) == 0x88u) {
        module_write((uint8_t)(p & 3u), value);
    } else if (p == 0x6fu) {
        module_page = value;                    // MEGAmodul: výběr stránky
    } else if ((p & 0xfcu) == 0x1cu) {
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
    pio_a = 0xff;
    pio_b = 0xff;
    pio_c = 0xff;
    pio_cwr = 0x9b;
    module_b = 0;
    module_c = 0;
    module_cwr = 0x90;
    module_page = 0;                            // RESET nuluje stránku
    pio_sound_bits = pio_c & 7u;
    pmd85_keyboard_reset();
    pmd85_tape_reset(active_variant->id != PMD85_VARIANT_1);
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
    pmd85_bus_reset(1);
}

void pmd85_bus_advance(uint32_t tstates) {
    PMD85_AUDIO_ADVANCE(tstates);
    pmd85_tape_advance(tstates);
}

uint8_t *pmd85_ram(void) { return machine_ram; }

