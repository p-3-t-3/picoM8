#include "sapi1.h"
#include "../../cpu/i8080/i8080.h"
#include "../../core/hot_sections.h"
#include "../../platform/emulation_profile.h"
#if PICOM8_ENABLE_AUDIO
#include "../../devices/sn76489.h"
#endif
#include <stdlib.h>
#include <string.h>

sapi1_state_t *sapi1;

int sapi1_allocate(void) {
    if (!sapi1) sapi1 = (sapi1_state_t *)calloc(1, sizeof *sapi1);
    return sapi1 != NULL;
}

static void map_ram(unsigned base, unsigned size) {
    for (unsigned a = base; a < base + size; a += 1024)
        sapi1->read_page[a >> 10] = sapi1->write_page[a >> 10] = machine_ram + a;
}

static void map_rom(unsigned bank, unsigned base, unsigned capacity) {
    const sapi1_rom_image_t *image = &sapi1->rom[bank];
    for (unsigned offset = 0; offset < capacity; offset += 1024) {
        sapi1->read_page[(base + offset) >> 10] =
            offset < image->size ? image->data + offset : NULL;
    }
}

int sapi1_commit(const sapi1_config_t *c, sapi1_rom_image_t images[5]) {
    char error[96];
    if (!sapi1_allocate() || !sapi1_config_validate(c, error, sizeof error)) return 0;
    for (unsigned i = 0; i < 5; ++i) {
        unsigned capacity = i == 0 && !c->jpr_rom_8k ? 4096 : 8192;
        if (c->rom[i].source && (!images[i].data || !images[i].size ||
            images[i].size > capacity || (images[i].size & 1023))) return 0;
    }
    for (unsigned i = 0; i < 5; ++i) {
        if (sapi1->rom[i].owned && sapi1->rom[i].data != images[i].data)
            free((void *)sapi1->rom[i].data);
        sapi1->rom[i] = images[i];
    }
    sapi1->config = *c;
    for (unsigned i = 0; i < 5; ++i) {
        char *path = sapi1->config.rom[i].path;
        size_t used = sapi1->config.rom[i].source == SAPI1_ROM_SD ? strlen(path) : 0;
        memset(path + used, 0, sizeof sapi1->config.rom[i].path - used);
    }
    memset(sapi1->installed, 0, sizeof sapi1->installed);
    for (unsigned i = 0; i < 8; ++i) sapi1->installed[c->slots[i]] = 1;
    memset(sapi1->read_page, 0, sizeof sapi1->read_page);
    memset(sapi1->write_page, 0, sizeof sapi1->write_page);
    if (c->jpr_ram) map_ram(0x2000, 1024);
    if (c->rom[0].source) map_rom(0, 0, c->jpr_rom_8k ? 8192 : 4096);
    if (sapi1->installed[SAPI1_AND]) map_ram(0x3800, 2048);
    for (unsigned i = 0; i < 2; ++i) {
        if (!sapi1->installed[i ? SAPI1_REM_B : SAPI1_REM_A]) continue;
        const sapi1_rem_config_t *r = &c->rem[i];
        map_ram(r->ram_window * 8192u, r->ram_kb * 1024u);
        for (unsigned row = 0; row < (r->eprom_2716 ? 2u : 1u); ++row)
            if (r->enabled[row]) map_rom(1 + i * 2 + row, r->window[row] * 8192u, 8192);
    }
    if (sapi1->installed[SAPI1_RAM]) {
        static const uint8_t window_kb[] = {40, 32, 48, 16};
        unsigned kb = c->ram_kb < window_kb[c->ram_jumpers] ? c->ram_kb : window_kb[c->ram_jumpers];
        map_ram(0x4000, kb * 1024u);
    }
    sapi1->reconfigure = 1;
    return 1;
}

static inline uint8_t interrupt_mask(void) {
    uint8_t mask = sapi1->external_irq;
    if (sapi1->installed[SAPI1_DSM] &&
        (((sapi1->dsm_control & 0x40) && sapi1->tbre) ||
         ((sapi1->dsm_control & 0x80) && sapi1->dr))) mask |= 1;
    return mask;
}

// Polled by the 8080 core before every instruction while INTE is set.
int PICOM8_I8080_FUNC(sapi1_irq_ack)(void) {
    if (sapi1->irq_disabled) return -1;
    uint8_t mask = interrupt_mask();
    if (!mask) return -1;
    for (int level = 7; level >= 0; --level) {
        if (!(mask & (1u << level))) continue;
        if ((sapi1->irq_status & 8) && level <= ((~sapi1->irq_status) & 7)) continue;
        sapi1->irq_disabled = 1;
        return 0xff - (level << 3);
    }
    return -1;
}

static void consul_pump(void) {
    if (sapi1->consul_current < 0 && sapi1->consul_ack == 2 &&
        sapi1->consul_tail != sapi1->consul_head) {
        sapi1->consul_current = sapi1->consul_queue[sapi1->consul_tail];
        sapi1->consul_tail = (sapi1->consul_tail + 1) & 31;
    }
}

void sapi1_consul_char(uint8_t value) {
    unsigned next = (sapi1->consul_head + 1) & 31;
    if (next == sapi1->consul_tail) return;
    sapi1->consul_queue[sapi1->consul_head] = value;
    sapi1->consul_head = (uint8_t)next;
}

// Only 2400-2FFF holds memory-mapped devices on reads (2400-33FF on writes);
// everything else, including every opcode fetch from RAM/ROM, takes one
// page lookup.
uint8_t PICOM8_I8080_FUNC(sapi1_mem_read)(uint16_t address) {
    if ((uint16_t)(address - 0x2400u) >= 0x0c00u) {
        const uint8_t *p = sapi1->read_page[address >> 10];
        return p ? p[address & 1023] : 0xff;
    }
    unsigned page = address >> 8;
    if (sapi1->config.keyboard_consul) {
        if (page == 0x24) { consul_pump(); return sapi1->consul_current < 0 ? 1 : 0; }
        if (page == 0x27) return sapi1->consul_ack == 3 ? 1 : 0;
        if (page == 0x28) {
            consul_pump();
            return sapi1->consul_current < 0 ? 0xff : (uint8_t)~sapi1->consul_current;
        }
    } else if ((address & 0xfc00) == 0x2400) {
        uint8_t rows = 0xff;
        for (unsigned i = 0; i < 5; ++i)
            if (!(sapi1->output & (1u << (4 - i)))) rows &= (uint8_t)~sapi1->matrix[i];
        return rows;
    }
    if ((address & 0xfc00) == 0x2800) return (uint8_t)~sapi1->auxiliary;
    if ((address & 0xfc00) == 0x2c00) return (uint8_t)~interrupt_mask();
    const uint8_t *p = sapi1->read_page[address >> 10];
    return p ? p[address & 1023] : 0xff;
}

void PICOM8_I8080_FUNC(sapi1_mem_write)(uint16_t address, uint8_t value) {
    if ((uint16_t)(address - 0x2400u) >= 0x1000u) {
        uint8_t *p = sapi1->write_page[address >> 10];
        if (p) p[address & 1023] = value;
        return;
    }
    unsigned page = address >> 8;
    if (sapi1->config.keyboard_consul &&
        (page == 0x24 || page == 0x27 || page == 0x28)) {
        if (page == 0x27) {
            sapi1->consul_ack = value;
            if (value == 3) sapi1->consul_current = -1;
            if (value == 2) consul_pump();
        }
        return;
    }
    switch (address & 0xfc00) {
    case 0x2400: sapi1->output = value; sapi1->output_seen |= value; return;
    case 0x2800: sapi1->p2_output = value; return;
    case 0x2c00: return;
    case 0x3000: sapi1->irq_status = value; sapi1->irq_disabled = 0; return;
    default: break;
    }
    uint8_t *p = sapi1->write_page[address >> 10];
    if (p) p[address & 1023] = value;
}

uint32_t sapi1_char_cycles(void) {
    static const uint8_t lengths[] = {5, 7, 6, 8};
    unsigned bits = 1 + lengths[(sapi1->uart_control >> 2) & 3] +
        ((sapi1->uart_control & 2) ? 2 : 1) + ((sapi1->uart_control & 1) ? 0 : 1);
    return (SAPI1_CPU_HZ * bits + 600) / 1200;
}

static void reset_uart(void) {
    sapi1->dr = sapi1->overrun = sapi1->tx_countdown = 0;
    sapi1->tbre = 1;
    sapi1->rx_data = 0;
    sapi1->rx_line_at = UINT64_MAX;
}

uint8_t PICOM8_I8080_FUNC(sapi1_io_read)(uint16_t port) {
    if (!sapi1->installed[SAPI1_DSM] || (port & 0xfc) != sapi1->config.dsm_base) return 0xff;
    switch (port & 3) {
    case 0: {
        uint8_t v = (sapi1->overrun ? 2 : 0) | (interrupt_mask() & 1);
        if (sapi1->rx_line_at != UINT64_MAX && (sapi1->dsm_control & 0x10)) {
            uint64_t bit = (sapi1->cycles - sapi1->rx_line_at) * 1200 / SAPI1_CPU_HZ;
            static const uint8_t lengths[] = {5, 7, 6, 8};
            unsigned width = lengths[(sapi1->uart_control >> 2) & 3];
            if (!bit || (bit <= width && !(sapi1->rx_line_byte & (1u << (bit - 1))))) v |= 0x10;
        }
        return v;
    }
    case 1: return 0x3f | (sapi1->tbre ? 0x40 : 0) | (sapi1->dr ? 0x80 : 0);
    case 2: sapi1->dr = 0; return sapi1->rx_data;
    default: return 0xff;
    }
}

void PICOM8_I8080_FUNC(sapi1_io_write)(uint16_t port, uint8_t value) {
    if (!sapi1->installed[SAPI1_DSM] || (port & 0xfc) != sapi1->config.dsm_base) return;
    switch (port & 3) {
    case 0: sapi1->dsm_control = value; break;
    case 1: sapi1->uart_control = value; break;
    case 2:
        sapi1->tx_data = value;
        sapi1->tbre = 0;
        sapi1->tx_countdown = (sapi1->dsm_control & 0x10) ? sapi1_char_cycles() : 1;
        break;
    case 3: reset_uart(); break;
    }
}

void sapi1_bus_reset(int power_on) {
    if (power_on || sapi1->reconfigure) {
        sapi1->input_reset = 0;
        memset(machine_ram, 0, MACHINE_RAM_SIZE);
        if (sapi1->installed[SAPI1_AND]) memset(machine_ram + 0x3800, 0x20, 2048);
    }
    sapi1->reconfigure = 0;
    memset(sapi1->matrix, 0, sizeof sapi1->matrix);
    memset(sapi1->previous_keys, 0, sizeof sapi1->previous_keys);
    sapi1->output = sapi1->p2_output = 0xff;
    sapi1->auxiliary = sapi1->irq_status = sapi1->irq_disabled = sapi1->external_irq = 0;
    sapi1->consul_current = -1;
    sapi1->consul_head = sapi1->consul_tail = 0;
    sapi1->consul_ack = 2;
    sapi1->cycles = sapi1->frame_target = 0;
    sapi1->dsm_control = sapi1->uart_control = 0;
    reset_uart();
    sapi1_tape_rewind();
    i8080_reset();
#if PICOM8_ENABLE_AUDIO
    sn76489_reset();
    sn76489_beeper_reset(SAPI1_CPU_HZ, 2000);
#endif
}

void sapi1_bus_boot(void) {
    i8080_init(sapi1_mem_read, sapi1_mem_write, sapi1_io_read, sapi1_io_write);
    i8080_set_interrupt_ack(sapi1_irq_ack);
    sapi1_bus_reset(1);
}

int PICOM8_I8080_FUNC(sapi1_step)(void) {
    emuprof_begin();
    int cycles = i8080_step();
    emuprof_phase(EMUPROF_DEVICES);
    sapi1->cycles += (unsigned)cycles;
    if (sapi1->installed[SAPI1_DSM]) {
        if (sapi1->tx_countdown) {
            if (sapi1->tx_countdown <= (unsigned)cycles) {
                sapi1->tx_countdown = 0;
                sapi1->tbre = 1;
            } else sapi1->tx_countdown -= (unsigned)cycles;
        }
        sapi1_tape_advance((unsigned)cycles);
        if (!sapi1->dr && (sapi1->dsm_control & 0x38) == 0x38) {
            int value = sapi1_tape_byte();
            if (value >= 0) {
                sapi1->rx_data = sapi1->rx_line_byte = (uint8_t)value;
                sapi1->rx_line_at = sapi1->cycles;
                sapi1->dr = 1;
            }
        }
    }
#if PICOM8_ENABLE_AUDIO
    emuprof_phase(EMUPROF_AUDIO);
    sn76489_beeper_clock(!sapi1->config.keyboard_consul && (sapi1->output & 0x40), (unsigned)cycles);
#endif
    emuprof_end();
    return cycles;
}
