// =====================================================================
// pmd85_module.h — zásuvný ROM modul a ROM MEGAmodul PMD 85.
// ---------------------------------------------------------------------
// Model vychází z webového emulátoru pmd85. Modul má vlastní 8255
// na portech F8–FB: F9/FA je 15bitová adresa, F8 datové okno. MEGAmodul
// (Nostalcomp / RM-TEAM) navíc přidává stránkovací registr na portu 6Fh:
// OUT 6Fh,NN vybere 32 kB stránku NN, takže obraz má až 256 × 32 kB =
// 8 MiB. Obyčejný modul je stránka 0. Registr nuluje RESET.
// Viz https://pmd85.borik.net/wiki/ROM_MEGAmodul
//
// Obraz se do RAM nenačítá — 8 MiB by se nevešlo a ani 32 kB modul se na
// haldu PMD 85 nevešel. Čte se ze SD přímo na Core 0 přes 4 kB okno,
// stejně jako kazeta. Monitor čte modul sekvenčně, takže okno se mění jen
// občas. Core 1 modul vkládá a vysouvá jen z menu, kdy Core 0 stojí.
// =====================================================================
#ifndef PICOM8_PMD85_MODULE_H
#define PICOM8_PMD85_MODULE_H

#include <stdint.h>

#define PMD85_MODULE_PAGE       0x8000u     // 32 kB = okno 8255 modulu
#define PMD85_MODULE_MAX_PAGES  256u        // 8bitový registr stránky

#ifdef __cplusplus
extern "C" {
#endif

// Core 1 (start, menu). Vrátí NULL, nebo text chyby; modul pak zůstane
// vysunutý.
const char *pmd85_module_insert(const char *path);
void pmd85_module_eject(void);

// Core 0 (sběrnice). Bajt obrazu na fyzickém offsetu (stránka × 32 kB +
// adresa); mimo obraz nebo bez modulu 0xFF jako prázdná patice.
uint8_t pmd85_module_byte(uint32_t offset);

#ifdef __cplusplus
}
#endif

#endif
