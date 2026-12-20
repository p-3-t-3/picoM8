// =====================================================================
// pmd85_tape.h — kazeta PMD 85 přes USART 8251 (porty 1E/1F).
// ---------------------------------------------------------------------
// 85-1 uses the byte-oriented USART path: RxRDY on 1F, data on 1E.
// The later monitors decode 1200-baud Manchester through DSR (status bit 7),
// advanced by emulated CPU cycles. Playback starts on the DSR edge-poll loop;
// ordinary keyboard/serial polling leaves an inserted tape at its beginning.
//
//   .pmd  surový proud pásky (leader 16×FF, 16×00, 16×55, hlavička, tělo)
//   .ptp  kontejner: před každým blokem 2 bajty délky (LE), odstraní se
//
// Soubor se čte přímo z SD na Core 0, když si monitor o bajt řekne, stejně
// jako kazeta Ondry. Core 1 kazetu vkládá a vysouvá jen z menu, kdy Core 0
// stojí. Zápis na pásku (MGSV) zatím není.
// The unmodelled transmitter stays idle: status bits TxRDY and TxEMPTY
// remain set; RxRDY requires an enabled receiver and an available tape byte.
// Hardware verified: asserting TxEMPTY lets the monitor finish tape loading.
// =====================================================================
#ifndef PICOM8_PMD85_TAPE_H
#define PICOM8_PMD85_TAPE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Core 1 (menu). Vrátí NULL, nebo text chyby.
const char *pmd85_tape_insert(const char *path);
void pmd85_tape_eject(void);
int  pmd85_tape_inserted(void);
int  pmd85_tape_progress_percent(void);   // 100 = dočteno

// Core 0: 8251 mode/command writes control receiver enable and internal
// reset. Data writes for MGSV are still discarded; TxEMPTY stays asserted.
uint8_t pmd85_tape_io_read(uint8_t port);
void pmd85_tape_io_write(uint8_t port, uint8_t value);
enum {
    PMD85_TAPE_USART = 0,                 // 85-1: bytes through the 8251
    PMD85_TAPE_DSR,                       // 85-2/2A/3: Manchester on DSR
    PMD85_TAPE_MATO                       // Mato: pulse code on PC7
};
void pmd85_tape_reset(int mode);
void pmd85_tape_advance(uint32_t tstates);
// Mato: PC7 level of the same tape bytes in Mato's pulse code. A read from
// the monitor's tape loader (`loader`) starts the tape, which stops again at
// the end of each file; `unit` is the monitor's delay constant (C07Ch).
// Returns 1 while no tape plays.
uint8_t pmd85_tape_mato_read(int loader, uint8_t unit);
void pmd85_tape_rewind(void);             // reset stroje pásku převine

#ifdef __cplusplus
}
#endif

#endif
