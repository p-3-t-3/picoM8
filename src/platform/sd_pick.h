// sd_pick.h — one file picker for every SD list in the runtime menus.
// Cassettes, snapshots, BIN files and ROM images all look and behave the
// same: optional fixed rows first ("-- vyjmout kazetu", built-in ROMs),
// then "SD" rows with size, unusable files marked "!", the current file
// highlighted and a scan error shown in the subtitle. The list lives only
// while the menu is open; only the chosen path survives.
#ifndef PICOM8_SD_PICK_H
#define PICOM8_SD_PICK_H

#include "sd_files.h"

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *title;              // "Výběr kazety"
    const char *unit;               // "MZF"
    const char *dir;                // "/mz800/tapes"
    const char *ext;                // "mzf,m12"
    const char *const *fixed;       // rows without a file, or NULL
    int fixed_count;
    const char *current;            // path to highlight, or NULL / ""
    int default_row;                // row when `current` is not listed
    const char *error_title;        // unusable file; NULL = generic text
    const char *empty_title;        // nothing to list; NULL = generic text
} sd_pick_t;

enum {
    SD_PICK_CANCEL = -1,            // Esc
    SD_PICK_NONE = 0,               // unusable file or empty list (reported)
    SD_PICK_FILE = 1                // a file; its path is in `path`
};
// A fixed row i returns SD_PICK_FIXED(i) and leaves `path` empty.
#define SD_PICK_FIXED(i) (2 + (i))

int sd_pick_file(const sd_pick_t *pick, char *path, size_t path_size);

// The shared row text of one SD file (also used by boot_media).
static inline void sd_pick_row(char *line, size_t size, const sd_file_entry_t *entry,
                               int usable) {
    snprintf(line, size, "SD%c %-26.26s %7lu B", usable ? ' ' : '!',
             entry ? entry->name : "?", (unsigned long)(entry ? entry->size : 0));
}

#ifdef __cplusplus
}
#endif
#endif
