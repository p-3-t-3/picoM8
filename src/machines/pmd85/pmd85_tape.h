// =====================================================================
// pmd85_tape.h — kazeta PMD 85 přes USART 8251 (porty 1E/1F).
// ---------------------------------------------------------------------
// Model vychází z webového emulátoru pmd85. Monitor čte pásku
// po bajtech: IN 1F / ANI 02 čeká na RxRDY, IN 1E vezme bajt. Signál na
// pásce se proto neemuluje, stačí předávat hotové bajty ze souboru.
//
//   .pmd  surový proud pásky (leader 16×FF, 16×00, 16×55, hlavička, tělo)
//   .ptp  kontejner: před každým blokem 2 bajty délky (LE), odstraní se
//
// Soubor se čte přímo z SD na Core 0, když si monitor o bajt řekne, stejně
// jako kazeta Ondry. Core 1 kazetu vkládá a vysouvá jen z menu, kdy Core 0
// stojí. Zápis na pásku (MGSV) zatím není.
// The unmodelled transmitter stays idle: status bits TxRDY and TxEMPTY
// remain set, while RxRDY indicates whether another tape byte is available.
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

// Core 0 (sběrnice). Zápisy na 1E/1F (mode a command 8251, data pro
// MGSV) nemají na bajtové čtení vliv, proto je sběrnice zahazuje.
uint8_t pmd85_tape_io_read(uint8_t port);
void pmd85_tape_rewind(void);             // reset stroje pásku převine

#ifdef __cplusplus
}
#endif

#endif
