// Cartridge MSX1 ze SD: /msx1/carts/*.rom. Obraz se přes cart_flash uloží
// do vyhrazené části flash a mapper ho pak čte přímo z XIP — do RAM by se
// MegaROM nevešla a 64 kB machine_ram patří stroji.
#ifndef PICOM8_MSX1_STORAGE_H
#define PICOM8_MSX1_STORAGE_H

#include "../../platform/sd_files.h"

#define MSX1_SD_CART_DIR "/msx1/carts"

// Systémová ROM: obraz BIOSu přesně 32 kB. Vestavěný je C-BIOS (MSX BASIC
// v něm není), takže kdo má vlastní stroj, dá si sem jeho BIOS. Soubor
// pojmenovaný MSX1_SD_BIOS_DEFAULT se vezme sám při startu, jako
// /pmd85/roms/monit1.rom u PMD 85.
#define MSX1_SD_ROM_DIR      "/msx1/roms"
#define MSX1_SD_BIOS_DEFAULT "bios.rom"

#ifdef __cplusplus
extern "C" {
#endif

// --- BIOS ze SD -----------------------------------------------------
int  msx1_bios_scan(void);                  // 0 = chyba, text v last_error
int  msx1_bios_count(void);
const sd_file_entry_t *msx1_bios_entry(int index);
void msx1_bios_release(void);

// Prázdná cesta nebo NULL = zpátky vestavěný C-BIOS. Obraz se uloží do
// systémové přihrádky flash a sběrnice ho pak čte přes XIP, takže s
// cartridge nesoupeří. Platí po obnovení stavu stroje po zapnutí.
int  msx1_bios_load(const char *path);

// Při bootu: /msx1/roms/bios.rom, pokud na kartě je. 1 i když tam není —
// 0 znamená, že soubor existuje, ale nejde použít (text v last_error).
int  msx1_bios_load_default(void);

const char *msx1_bios_name(void);           // "vestavěný C-BIOS" nebo jméno
const char *msx1_bios_path(void);           // prázdné = vestavěný
const char *msx1_bios_detail(void);
const char *msx1_bios_last_error(void);

// --- cartridge ------------------------------------------------------
int  msx1_cart_scan(void);                  // 0 = chyba, text v last_error
int  msx1_cart_count(void);
const sd_file_entry_t *msx1_cart_entry(int index);
void msx1_cart_release(void);

// Prázdná cesta nebo NULL = vyjmout cartridge (holý BASIC).
int  msx1_cart_load(const char *path);

// Ruční volba mapperu pro případ, že detekce hádá špatně. 0 = Auto,
// dál podle msx_cart_mapper_t. Projeví se při dalším nahrání cartridge.
void msx1_cart_set_mapper(int mapper);
int  msx1_cart_get_mapper(void);
const char *msx1_cart_mapper_label(int mapper);
const char *msx1_cart_name(void);
const char *msx1_cart_path(void);
const char *msx1_cart_detail(void);         // jméno + mapper + velikost
const char *msx1_cart_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
