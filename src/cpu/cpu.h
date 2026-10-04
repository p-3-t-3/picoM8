// =====================================================================
// cpu.h — kontrakt procesoru pro picoM8.
// ---------------------------------------------------------------------
// V jedné binárce je víc procesorů (Ondra jede na Z80, PMD 85 na i8080),
// ale žádná tabulka ukazatelů na funkce tu pořád není. Procesor se váže
// při překladu *stroje*: soubory stroje includují adaptér svého procesoru
// (cpu/z80/z80_adapter.h, cpu/i8080/i8080_adapter.h) a ten dodá níže
// popsané funkce jako static inline. V horké smyčce z cpu_step() zbude
// přímé volání jádra; na Cortexu-M0+ by nepřímé volání stálo víc, než
// kolik by běhová volba procesoru přinesla.
//
// Jedna překladová jednotka smí includovat jen jeden adaptér.
//
// Každý adaptér dodá:
//   void cpu_bind_bus(const cpu_bus_t *bus);
//   void cpu_reset(void);
//   int  cpu_step(void);                     // vrátí počet T-taktů
//   void cpu_interrupt(int non_maskable, int data);
//   void cpu_get_common_state(cpu_common_state_t *s);
//   #define PICOM8_CPU_NAME "..."
//
// The machine supplies memory and I/O callbacks through cpu_bind_bus().
// Each CPU adapter implements this common contract for its core.
// =====================================================================
#ifndef PICOM8_CPU_H
#define PICOM8_CPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t (*mem_read)(uint16_t addr);
    void    (*mem_write)(uint16_t addr, uint8_t value);
    uint8_t (*io_read)(uint16_t port);
    void    (*io_write)(uint16_t port, uint8_t value);
} cpu_bus_t;

// Registrový stav v rozsahu, který sdílí Z80 i i8080. Procesory se
// zbytkem (IX/IY, zálohované registry) ho rozšiřují ve vlastní hlavičce;
// ladicí a snapshotové nástroje vystačí s tímhle průnikem.
typedef struct {
    uint16_t pc, sp;
    uint8_t  a, f, b, c, d, e, h, l;
    uint8_t  halted;
} cpu_common_state_t;

#ifdef __cplusplus
}
#endif

#endif
