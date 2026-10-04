#ifndef PICOM8_PMD85_STORAGE_H
#define PICOM8_PMD85_STORAGE_H

#include "../../platform/sd_files.h"

#define PMD85_SD_ROM_DIR    "/pmd85/roms"
#define PMD85_SD_MODULE_DIR "/pmd85/modules"
#define PMD85_SD_TAPE_DIR   "/pmd85/tapes"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PMD85_MEDIA_MONITOR = 0,        // /pmd85/roms/*.rom, přesně 4 kB
    PMD85_MEDIA_MODULE,             // /pmd85/modules/*.rmm a *.mrm, až 8 MiB
    PMD85_MEDIA_TAPE,               // /pmd85/tapes/*.pmd a *.ptp
    PMD85_MEDIA_COUNT
} pmd85_media_t;

// Core 1, před bootem: vestavěný monitor, pak monitor a BASIC modul ze
// SD, pokud tam jsou. Bez SD karty stroj naběhne s vestavěným monitorem.
// Vrátí 0, když soubor na kartě je, ale načíst nejde (text v last_error).
int pmd85_storage_load_boot_assets(void);
const char *pmd85_storage_last_error(void);

// Co je právě v monitoru a v modulu: jméno do menu a cesta na SD.
// Prázdná cesta = vestavěný monitor / žádný modul / bez kazety.
const char *pmd85_storage_name(pmd85_media_t media);
const char *pmd85_storage_path(pmd85_media_t media);

// Seznam souborů pro menu. Po výběru se má uvolnit, na haldě PMD 85
// by jinak zbytečně ležely ~4,7 kB.
int pmd85_storage_scan(pmd85_media_t media);    // 0 = chyba v last_error
int pmd85_storage_count(pmd85_media_t media);
const sd_file_entry_t *pmd85_storage_entry(pmd85_media_t media, int index);
void pmd85_storage_release(pmd85_media_t media);

// Core 1 při zastaveném Core 0. Prázdná cesta nebo NULL = vestavěný
// monitor / vyjmout modul / vysunout kazetu. Vrátí 0 při chybě (text v last_error). Co pak
// v monitoru a modulu opravdu je, řekne pmd85_storage_name(): špatná
// velikost nic nezmění, chyba čtení vrátí vestavěný monitor; modul
// po chybě zůstane vysunutý.
int pmd85_storage_load(pmd85_media_t media, const char *path);

#ifdef __cplusplus
}
#endif

#endif
