// =====================================================================
// sd_files.h — SD karta a výpis souborů, sdílené všemi stroji.
// ---------------------------------------------------------------------
// SD používá SPI1: SCK GP10, MOSI GP11, MISO GP12, CS GP13. Každý stroj
// má na kartě vlastní adresář (/ondra/..., /pmd85/...), ale inicializace,
// procházení adresáře, řazení jmen a čtení souborů jsou pro všechny
// stejné.
//
// Volá se z Core 1 (menu, prepare()). Dlouhé operace průběžně obsluhují
// USB host, aby klávesnice neodpadla.
// =====================================================================
#ifndef PICOM8_SD_FILES_H
#define PICOM8_SD_FILES_H

#include <stddef.h>
#include <stdint.h>

// RP2040 defaults keep each list entry small. Platforms with more RAM can
// override all three limits through build flags without forking the menu.
#ifndef SD_FILE_NAME_MAX
#define SD_FILE_NAME_MAX  64
#endif
#ifndef SD_FILE_PATH_MAX
#define SD_FILE_PATH_MAX  80
#endif
// Nejvíc souborů v jednom seznamu. Na RP2040 ho drží RAM; raspiM8 limity
// přes build flags zvedá.
#ifndef SD_FILE_LIST_MAX
#define SD_FILE_LIST_MAX  64
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Připojí kartu; opakované volání po úspěchu nic nedělá.
int sd_card_init(void);
const char *sd_card_last_error(void);

// `name` points into `path` (its base name), so a list entry holds each
// name once: 92 instead of 152 bytes on RP2040. For an unusable entry
// `path` holds only the shortened name and must not be opened; menu rows
// mark such entries with "!".
typedef struct {
    const char *name;
    char path[SD_FILE_PATH_MAX];
    uint32_t size;
    uint8_t flags;
} sd_file_entry_t;

enum {
    SD_FILE_ENTRY_NAME_TOO_LONG = 1u << 0,
    SD_FILE_ENTRY_PATH_TOO_LONG = 1u << 1
};

// A marked entry remains visible in the menu but must not be opened using
// its truncated path. Its displayed name starts with "! ".
int sd_file_entry_usable(const sd_file_entry_t *entry);
const char *sd_file_entry_error(const sd_file_entry_t *entry);

// Seřazený seznam souborů s danou příponou v jednom adresáři. Pole
// položek se alokuje až při prvním skenu, takže stroj, který se nespustí,
// za seznam neplatí RAM.
typedef struct {
    const char *dir;                // "/ondra/bins"
    const char *ext;                // "bin" nebo "pmd,ptp"; malými, bez tečky
    sd_file_entry_t *entries;
    int count;
    int capacity;
} sd_file_list_t;

// Vrátí 0 při chybě, text je v sd_card_last_error().
int sd_file_list_scan(sd_file_list_t *list);
const sd_file_entry_t *sd_file_list_get(const sd_file_list_t *list, int index);
// Uvolní pole položek; další sken ho alokuje znovu. Pro stroje, kterým
// na haldě záleží na každém kilobajtu (PMD 85 a jeho ROM modul).
void sd_file_list_free(sd_file_list_t *list);

// One transient browser shared by all ordinary single-file menus. Only the
// selected path may outlive the menu; callers must copy it before release.
int sd_file_browser_scan(const char *dir, const char *ext);
int sd_file_browser_count(void);
const sd_file_entry_t *sd_file_browser_get(int index);
void sd_file_browser_release(void);

// Pomocníci pro jména souborů.
void sd_copy_name(char *dst, size_t dst_len, const char *src);
int sd_name_compare(const char *a, const char *b);   // bez ohledu na velikost
const char *sd_base_name(const char *path);
int sd_is_hidden_name(const char *path);
int sd_has_extension(const char *name, const char *ext);
void sd_join_path(char *dst, size_t dst_len, const char *dir,
                  const char *name);

#ifdef __cplusplus
}

#include <SD.h>

// Přečte přesně len bajtů; mezi bloky obslouží USB host.
int sd_read_exact(File &file, uint8_t *dst, size_t len);
#endif

#endif
