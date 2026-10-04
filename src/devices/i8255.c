#include "i8255.h"

// Řídicí slovo v režimu nastavení (bit 7 = 1):
//   bit 6..5  režim skupiny A (00 = mode 0, 01 = mode 1, 1x = mode 2)
//   bit 4     port A    0 = výstup, 1 = vstup
//   bit 3     port C horní půlka
//   bit 2     režim skupiny B (0 = mode 0, 1 = mode 1)
//   bit 1     port B
//   bit 0     port C dolní půlka
#define CTRL_MODE_SET   0x80
#define CTRL_A_INPUT    0x10
#define CTRL_CHI_INPUT  0x08
#define CTRL_B_INPUT    0x02
#define CTRL_CLO_INPUT  0x01
#define CTRL_GROUP_A_MODE(c) (((c) >> 5) & 3u)
#define CTRL_GROUP_B_MODE(c) (((c) >> 2) & 1u)

void i8255_reset(i8255_t *ppi) {
    if (!ppi) return;
    // Po RESETu jsou všechny porty vstupní, což odpovídá 0x9B.
    ppi->control = 0x9B;
    ppi->out[0] = ppi->out[1] = ppi->out[2] = 0;
    if (ppi->write_pins) {
        ppi->write_pins(ppi, 0, 0);
        ppi->write_pins(ppi, 1, 0);
        ppi->write_pins(ppi, 2, 0);
    }
}

int i8255_mode_supported(const i8255_t *ppi) {
    if (!ppi) return 0;
    return CTRL_GROUP_A_MODE(ppi->control) == 0 &&
           CTRL_GROUP_B_MODE(ppi->control) == 0;
}

uint8_t i8255_port_c_output_mask(const i8255_t *ppi) {
    if (!ppi) return 0;
    uint8_t mask = 0;
    if (!(ppi->control & CTRL_CLO_INPUT)) mask |= 0x0F;
    if (!(ppi->control & CTRL_CHI_INPUT)) mask |= 0xF0;
    return mask;
}

int i8255_port_is_output(const i8255_t *ppi, int port) {
    if (!ppi) return 0;
    switch (port) {
        case 0: return (ppi->control & CTRL_A_INPUT) == 0;
        case 1: return (ppi->control & CTRL_B_INPUT) == 0;
        case 2: return i8255_port_c_output_mask(ppi) == 0xFF;
        default: return 0;
    }
}

// Port nastavený jako výstup vrací při čtení obsah latche, vstupní port
// aktuální úroveň na pinech. Port C se čte po půlkách, protože každá může
// mít jiný směr.
static uint8_t read_port(i8255_t *ppi, int port) {
    uint8_t pins = ppi->read_pins ? ppi->read_pins(ppi, port) : 0xFF;

    if (port == 2) {
        uint8_t mask = i8255_port_c_output_mask(ppi);
        return (uint8_t)((ppi->out[2] & mask) | (pins & (uint8_t)~mask));
    }
    return i8255_port_is_output(ppi, port) ? ppi->out[port] : pins;
}

uint8_t i8255_read(i8255_t *ppi, uint8_t addr) {
    if (!ppi) return 0xFF;
    switch (addr & 3u) {
        case 0: case 1: case 2:
            return read_port(ppi, addr & 3u);
        default:
            // Skutečný 8255 řídicí slovo zpět nečte; sběrnice zůstane
            // vysoko. Stroje, které si control pamatují, si ho drží samy.
            return 0xFF;
    }
}

static void write_port(i8255_t *ppi, int port, uint8_t value) {
    ppi->out[port] = value;
    if (ppi->write_pins) ppi->write_pins(ppi, port, value);
}

void i8255_write(i8255_t *ppi, uint8_t addr, uint8_t value) {
    if (!ppi) return;

    switch (addr & 3u) {
        case 0: case 1: case 2:
            write_port(ppi, (int)(addr & 3u), value);
            return;

        case 3:
            if (value & CTRL_MODE_SET) {
                // Nové řídicí slovo nuluje výstupní latche — reálný obvod
                // se při změně režimu chová stejně a stroje na to spoléhají.
                ppi->control = value;
                ppi->out[0] = ppi->out[1] = ppi->out[2] = 0;
                if (ppi->write_pins) {
                    ppi->write_pins(ppi, 0, 0);
                    ppi->write_pins(ppi, 1, 0);
                    ppi->write_pins(ppi, 2, 0);
                }
            } else {
                // BSR: bit 0 určuje set/reset, bity 3..1 vybírají bit
                // portu C. Ostatní porty a řídicí slovo zůstávají.
                uint8_t bit = (uint8_t)(1u << ((value >> 1) & 7u));
                if (value & 1u) ppi->out[2] |= bit;
                else            ppi->out[2] &= (uint8_t)~bit;
                if (ppi->write_pins) ppi->write_pins(ppi, 2, ppi->out[2]);
            }
            return;
    }
}
