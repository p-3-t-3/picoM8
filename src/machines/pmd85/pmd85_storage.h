#ifndef PICOM8_PMD85_STORAGE_H
#define PICOM8_PMD85_STORAGE_H

#include "../../platform/sd_files.h"
#include "pmd85.h"

#define PMD85_SD_ROM_DIR    "/pmd85/roms"
#define PMD85_SD_MODULE_DIR "/pmd85/modules"
#define PMD85_SD_TAPE_DIR   "/pmd85/tapes"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PMD85_MEDIA_MONITOR = 0,        // /pmd85/roms/*.rom: 4 KB, 8 KB on 85-3
    PMD85_MEDIA_MODULE,             // /pmd85/modules/*.rmm a *.mrm, až 8 MiB
    PMD85_MEDIA_TAPE,               // /pmd85/tapes/*.pmd a *.ptp
    PMD85_MEDIA_COUNT
} pmd85_media_t;

// Core 1 before boot: selected model's monitor/default BASIC and tape eject.
// Only 85-1 can boot without its SD monitor. Returns 0 on monitor failure.
int pmd85_storage_load_boot_assets(void);
// Load the model's monitor and optional BASIC from the shared directories.
// Failure preserves the previous monitor/model. Only 85-1 has a built-in
// fallback. A module error is a warning in last_error, not a boot failure.
int pmd85_storage_load_model(pmd85_variant_id_t id);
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

// Core 1 while the CPU is paused. Empty monitor path selects the built-in
// 85-1 ROM only; empty module/tape paths eject them. A failed monitor read
// preserves the previous image. A failed module insert leaves it ejected.
int pmd85_storage_load(pmd85_media_t media, const char *path);

#ifdef __cplusplus
}
#endif

#endif
