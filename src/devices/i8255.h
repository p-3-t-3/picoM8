// =====================================================================
// i8255.h — paralelní brána 8255 PPI.
// ---------------------------------------------------------------------
// Instance je samostatná struktura, takže stroj může mít víc obvodů
// (PMD 85 jich má několik). Vstupní úrovně na pinech dodává stroj přes
// callbacky; výstupní se hlásí stejnou cestou, takže obvod sám nic
// o klávesnici, tiskárně ani pásce neví.
//
// Implementovaný je režim 0 (jednoduchý vstup/výstup) a BSR pro
// jednotlivé bity portu C — to pokrývá domácí osmibity. Režimy 1 a 2
// (handshake se signály OBF/IBF/INTR) implementované nejsou; kdyby je
// nějaký stroj potřeboval, control word se přijme, ale piny se chovají
// jako v režimu 0, a i8255_mode_supported() vrátí 0.
// =====================================================================
#ifndef PICOM8_I8255_H
#define PICOM8_I8255_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct i8255 i8255_t;

struct i8255 {
    uint8_t control;       // poslední zapsané řídicí slovo
    uint8_t out[3];        // latch výstupů portů A, B, C
    void   *owner;         // libovolný kontext stroje

    // Stroj dodá úroveň na vstupních pinech portu (0..2).
    uint8_t (*read_pins)(i8255_t *ppi, int port);
    // Stroj dostane novou hodnotu na výstupních pinech portu (0..2).
    void    (*write_pins)(i8255_t *ppi, int port, uint8_t value);
};

// Uvede obvod do stavu po RESET: control = 0x9B, tedy všechny porty
// vstupní, a výstupní latche vynulované.
void    i8255_reset(i8255_t *ppi);

// Adresa 0..2 jsou porty A/B/C, adresa 3 je řídicí registr.
uint8_t i8255_read(i8255_t *ppi, uint8_t addr);
void    i8255_write(i8255_t *ppi, uint8_t addr, uint8_t value);

// 1, když je aktuální control word v režimu 0 pro obě skupiny.
int     i8255_mode_supported(const i8255_t *ppi);

// Je daný port (0..2) nastavený jako výstupní? Port C se dělí na dolní
// a horní půlku, takže pro něj vrací masku bitů, ne 0/1.
int     i8255_port_is_output(const i8255_t *ppi, int port);
uint8_t i8255_port_c_output_mask(const i8255_t *ppi);

#ifdef __cplusplus
}
#endif

#endif
