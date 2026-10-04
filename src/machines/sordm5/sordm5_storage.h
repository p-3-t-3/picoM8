// Cartridge a monitor SORD M5 ze SD. Obrazy jdou do vyhrazené flash
// (cart_flash) a sběrnice je čte přes XIP, stejně jako BIOS a cartridge
// u MSX1 — machine_ram tím zůstane celých 64 kB RAM. Volá Core 1, když
// Core 0 stojí.
#ifndef PICOM8_SORDM5_STORAGE_H
#define PICOM8_SORDM5_STORAGE_H

#include "../../platform/sd_files.h"

#define SORDM5_SD_CART_DIR "/sordm5/carts"

// Systémová ROM: obraz monitoru přesně 8 kB. Soubor pojmenovaný
// SORDM5_SD_MONITOR_DEFAULT se vezme sám při startu, stejně jako
// /pmd85/roms/monit1.rom u PMD 85 a /msx1/roms/bios.rom u MSX1.
#define SORDM5_SD_ROM_DIR         "/sordm5/roms"
#define SORDM5_SD_MONITOR_DEFAULT "monitor.rom"

#ifdef __cplusplus
extern "C" {
#endif

// --- monitor ze SD --------------------------------------------------
int  sordm5_monitor_scan(void);             // 0 = chyba, text v last_error
int  sordm5_monitor_count(void);
const sd_file_entry_t *sordm5_monitor_entry(int index);
void sordm5_monitor_release(void);

// Prázdná cesta nebo NULL = vestavěný monitor. Ukládá se do systémové
// přihrádky flash; po výměně se obnoví stav stroje po zapnutí.
int  sordm5_monitor_load(const char *path);

// Při bootu: /sordm5/roms/monitor.rom, pokud na kartě je. 1 i když tam
// není — 0 znamená, že soubor existuje, ale nejde použít.
int  sordm5_monitor_load_default(void);

const char *sordm5_monitor_name(void);      // "vestavěný" nebo jméno
const char *sordm5_monitor_path(void);      // prázdné = vestavěný
const char *sordm5_monitor_last_error(void);

// --- cartridge ------------------------------------------------------
int  sordm5_cart_scan(void);                // 0 = chyba, text v last_error
int  sordm5_cart_count(void);
const sd_file_entry_t *sordm5_cart_entry(int index);
void sordm5_cart_release(void);             // uvolní seznam souborů

// Prázdná cesta nebo NULL = vyjmout cartridge (jen monitor).
int  sordm5_cart_load(const char *path);
void sordm5_cart_load_builtin(void);        // vestavěný BASIC-F
const char *sordm5_cart_name(void);         // co je zasunuté
int  sordm5_cart_is_builtin(void);
const char *sordm5_cart_path(void);
const char *sordm5_cart_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
