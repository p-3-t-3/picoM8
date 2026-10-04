#include "pmd85.h"
#include "pmd85_module.h"
#include "pmd85_tape.h"
#include "../../core/machine.h"
#include "../../cpu/i8080/i8080_adapter.h"

#include <string.h>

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

static uint8_t monitor_rom[PMD85_MONITOR_SIZE];

static const pmd85_variant_t *active_variant;
static uint8_t reset_shadow;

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
    pmd85_load_monitor(pmd85_monit1_rom, (uint32_t)pmd85_monit1_rom_len);
}

void pmd85_load_monitor(const uint8_t *data, uint32_t len) {
    pmd85_monitor_clear();
    pmd85_monitor_write(0, data, len);
}

void pmd85_monitor_clear(void) {
    memset(monitor_rom, 0xff, sizeof monitor_rom);
}

void pmd85_monitor_write(uint16_t offset, const uint8_t *data, uint32_t len) {
    if (!data || offset >= PMD85_MONITOR_SIZE) return;
    if (len > PMD85_MONITOR_SIZE - offset) len = PMD85_MONITOR_SIZE - offset;
    memcpy(monitor_rom + offset, data, len);
}

static void update_sound_bits(void) {
    uint8_t bits = pio_c & 7u;
    if (bits == pio_sound_bits) return;
    pio_sound_bits = bits;
    PMD85_AUDIO_SET_BITS(bits);
}

static uint8_t mem_read(uint16_t addr) {
    if (reset_shadow && addr < 0x4000u) {
        uint8_t block = (uint8_t)((addr >> 12) & 0x0f);
        if (block == 0 || block == 2)
            return monitor_rom[addr & 0x0fffu];
        return 0xff;
    }

    if (addr < 0x8000u) return machine_ram[addr];
    if (addr < 0x9000u) return monitor_rom[addr & 0x0fffu];
    if (addr < 0xa000u) return 0xff;
    if (addr < 0xb000u) return monitor_rom[addr & 0x0fffu];
    if (addr < 0xc000u) return 0xff;
    return machine_ram[addr];
}

static void mem_write(uint16_t addr, uint8_t value) {
    if (addr < 0x8000u || addr >= PMD85_VRAM_START)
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
    case 2: return pio_c;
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
    if ((p & 0xfcu) == 0xf4u) return pio_read((uint8_t)(p & 3u));
    if ((p & 0xfcu) == 0xf8u) return module_read((uint8_t)(p & 3u));
    if ((p & 0xfeu) == 0x1eu) return pmd85_tape_io_read(p);   // 8251 kazeta
    return 0xff;
}

static void io_write(uint16_t port, uint8_t value) {
    uint8_t p = (uint8_t)port;
    if ((p & 0xfcu) == 0xf4u) {
        pio_write((uint8_t)(p & 3u), value);
    } else if ((p & 0xfcu) == 0xf8u) {
        module_write((uint8_t)(p & 3u), value);
    } else if (p == 0x6fu) {
        module_page = value;                    // MEGAmodul: výběr stránky
    }
}

static const cpu_bus_t pmd85_cpu_bus = {
    .mem_read = mem_read,
    .mem_write = mem_write,
    .io_read = io_read,
    .io_write = io_write,
};

void pmd85_bus_reset(int clear_ram) {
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
    pmd85_tape_rewind();
    PMD85_AUDIO_RESET();
    cpu_reset();
}

// Monitor a modul připraví předem prepare() na Core 1 (vestavěný monitor
// nebo soubory ze SD); tady se už jen naváže sběrnice a resetuje.
void pmd85_bus_init(const pmd85_variant_t *variant) {
    active_variant = variant ? variant : pmd85_default_variant();
    pmd85_video_mode_set((int)active_variant->video_mode);
    cpu_bind_bus(&pmd85_cpu_bus);
    pmd85_bus_reset(1);
}

void pmd85_bus_advance(uint32_t tstates) {
    PMD85_AUDIO_ADVANCE(tstates);
}

uint8_t *pmd85_ram(void) { return machine_ram; }

