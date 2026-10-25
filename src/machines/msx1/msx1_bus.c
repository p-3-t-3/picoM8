#include "msx1.h"
#include "msx1_cartridge.h"
#include "../../core/hot_sections.h"
#include "../../cpu/z80/z80_adapter.h"
#include "../../cpu/z80/z80.h"
#include "../../devices/ay8910.h"
#include "../../platform/joystick.h"

#include <stdlib.h>
#include <string.h>

static const uint8_t *bios = msx1_cbios;
static tms9918_t *vdp;                  // alokuje se až po výběru stroje

// 8255: port A vybírá primární slot pro každou 16kB stránku, port C řádek
// klávesnice. Slot 3 je rozšířený a RAM sedí v podslotu 3-2; čtení registru
// podslotů je na skutečném MSX invertované.
static uint8_t ppi_a;
static uint8_t ppi_c;
static uint8_t ppi_control;
static uint8_t slot3_secondary;

// The HAT is joystick 1. PSG R15 bit 6 selects the emulated connector;
// bit 4 drives joystick 1's common return, and bits 0..3 are open-collector
// trigger outputs. They affect emulated input only, never the physical GPIOs.
static uint8_t psg_port_a_read(uint8_t port_b) {
    const unsigned port = (port_b >> 6) & 1u;
    uint8_t value = 0xffu;
    if (!port && !(port_b & 0x10u)) value &= (uint8_t)~joystick_read();
    const uint8_t triggers = (uint8_t)((port_b >> (port * 2u)) & 3u);
    value &= (uint8_t)(0xcfu | (triggers << 4));
    return value;
}

static inline uint8_t selected_slot(uint16_t address) {
    return (uint8_t)((ppi_a >> ((address >> 14) * 2)) & 3u);
}

static uint8_t PICOM8_HOT_FUNC(mem_read)(uint16_t address) {
    if (address == 0xffffu && selected_slot(address) == 3)
        return (uint8_t)~slot3_secondary;

    switch (selected_slot(address)) {
    case 0:
        return address < MSX1_BIOS_SIZE ? bios[address] : 0xffu;
    case 1:
        return msx_cart_read(address);
    case 3: {
        unsigned secondary = (slot3_secondary >> ((address >> 14) * 2)) & 3u;
        return secondary == 2 ? machine_ram[address] : 0xffu;
    }
    default:
        return 0xffu;                   // slot 2 je prázdný
    }
}

static void PICOM8_HOT_FUNC(mem_write)(uint16_t address, uint8_t value) {
    if (address == 0xffffu && selected_slot(address) == 3) {
        slot3_secondary = value;
        return;
    }

    switch (selected_slot(address)) {
    case 1:
        msx_cart_write(address, value);
        break;
    case 3: {
        unsigned secondary = (slot3_secondary >> ((address >> 14) * 2)) & 3u;
        if (secondary == 2) machine_ram[address] = value;
        break;
    }
    default:
        break;
    }
}

static uint8_t ppi_read(uint8_t reg) {
    switch (reg & 3u) {
    case 0: return ppi_a;
    case 1: return msx1_keyboard_row(ppi_c & 0x0fu);
    case 2: return ppi_c;
    default: return ppi_control;        // na HW je řídicí slovo jen zápisové
    }
}

static void ppi_write_c(uint8_t value) {
    // Horní bity jsou motor a výstup kazety, LED CAPS a klapot kláves —
    // drží se, ale zatím nikam nevedou.
    ppi_c = value;
}

static void ppi_write(uint8_t reg, uint8_t value) {
    switch (reg & 3u) {
    case 0:
        ppi_a = value;
        break;
    case 1:
        break;                          // port B je na MSX vstup z klávesnice
    case 2:
        ppi_write_c(value);
        break;
    default:
        if (value & 0x80u) {            // mode-set nuluje výstupní latche
            ppi_control = value;
            ppi_a = 0;
            ppi_write_c(0);
        } else {
            uint8_t mask = (uint8_t)(1u << ((value >> 1) & 7u));
            ppi_write_c((value & 1u) ? (uint8_t)(ppi_c | mask)
                                     : (uint8_t)(ppi_c & ~mask));
        }
        break;
    }
}

static uint8_t PICOM8_HOT_FUNC(io_read)(uint16_t port16) {
    uint8_t port = (uint8_t)port16;
    switch (port) {
    case 0x98: return vdp ? vdp_read_data(vdp) : 0xffu;
    case 0x99: return vdp ? vdp_read_status(vdp) : 0xffu;
    case 0xa2: return ay8910_read_data();
    case 0xa8: case 0xa9: case 0xaa: case 0xab:
        return ppi_read((uint8_t)(port - 0xa8u));
    default: return 0xffu;
    }
}

static void PICOM8_HOT_FUNC(io_write)(uint16_t port16, uint8_t value) {
    uint8_t port = (uint8_t)port16;
    switch (port) {
    case 0x98: if (vdp) vdp_write_data(vdp, value); break;
    case 0x99: if (vdp) vdp_write_control(vdp, value); break;
    case 0xa0: ay8910_write_addr(value); break;
    case 0xa1: ay8910_write_data(value); break;
    case 0xa8: case 0xa9: case 0xaa: case 0xab:
        ppi_write((uint8_t)(port - 0xa8u), value);
        break;
    default: break;
    }
}

static const cpu_bus_t msx1_cpu_bus = {
    .mem_read = mem_read,
    .mem_write = mem_write,
    .io_read = io_read,
    .io_write = io_write,
};

int msx1_alloc_vdp(void) {
    if (!vdp) vdp = (tms9918_t *)calloc(1, sizeof *vdp);
    return vdp != NULL;
}

void msx1_release_vdp(void) {
    free(vdp);
    vdp = NULL;
}

tms9918_t *msx1_vdp(void) { return vdp; }

void msx1_bus_set_bios(const uint8_t *rom) {
    bios = rom ? rom : msx1_cbios;
}

void msx1_bus_reset(int cold) {
    if (cold) {
        // OpenMSX popisuje u VG 8020/20 vzorek paměti po zapnutí jako 00 FF.
        // Vynulovaná RAM vypadá BIOSu jako teplý start a přeskočí inicializaci
        // rozšíření a cartridge.
        for (unsigned i = 0; i < MACHINE_RAM_SIZE; ++i)
            machine_ram[i] = (i & 1u) ? 0xffu : 0x00u;
    }
    msx_cart_reset();
    ay8910_reset();
    ay8910_set_port_a_reader(psg_port_a_read);
    if (vdp) vdp_reset(vdp);
    ppi_a = 0;                          // po resetu je všude slot 0
    slot3_secondary = 0;
    ppi_c = 0;
    ppi_control = 0x9bu;                // všechny brány vstup
    msx1_keyboard_reset();
    cpu_reset();
}

void msx1_bus_init(void) {
    if (vdp) tms9918_video_bind(vdp);
    cpu_bind_bus(&msx1_cpu_bus);
    msx1_bus_reset(1);
}

// VDP INT visí přímo na INT procesoru a drží se, dokud software nepřečte
// stav VDP a nesmaže bit 7.
static void PICOM8_HOT_FUNC(service_vdp_irq)(void) {
    if (!vdp) return;
    if ((vdp->status & 0x80u) && vdp_interrupt_enabled(vdp) &&
        z80_get_iff1() && !z80_pending_delayed_ei())
        cpu_interrupt(0, 0xff);
}

int PICOM8_HOT_FUNC(msx1_run_frame)(void) {
    const int target = (int)((MSX1_CPU_HZ + MSX1_FPS / 2) / MSX1_FPS);
    int cycles = 0;

    while (cycles < target) {
        cycles += cpu_step();
        service_vdp_irq();
    }

    if (vdp) {
        vdp_begin_vblank(vdp);
        service_vdp_irq();
    }
    video_publish();
    return cycles;
}
