#ifndef PICOM8_BOOT_MEDIA_H
#define PICOM8_BOOT_MEDIA_H

#include "sd_files.h"

#ifdef __cplusplus
extern "C" {
#endif

// One shared selector for system ROMs and cartridges. Lists remain owned
// by the SD browser; only a selected path survives releasing the list.
typedef struct {
    const char *title;
    const char *unit;
    const char *builtin_label; // NULL means media is required.
    const char *default_name;  // Prefer this SD image at boot, otherwise first valid SD image.
    const char *error_title;
    const char *empty_message;
    uint32_t min_size, max_size;
    int (*scan)(void);
    int (*count)(void);
    const sd_file_entry_t *(*entry)(int);
    void (*release)(void);
    const char *(*active_path)(void);
    int (*load)(const char *);
    const char *(*last_error)(void);
    // settings.h key of the remembered choice (NULL = not remembered).
    // At startup it wins over default_name; a successful load stores it.
    const char *setting_key;
} boot_media_t;

// 1 = loaded, 0 = error, -1 = cancelled / required media unavailable.
// Startup skips empty lists and restores a built-in fallback after errors.
int boot_media_choose(const boot_media_t *media, unsigned flags, int startup);

// Runtime menus collect a choice first and load it on "Použít změny".
// pick: 1 = path chosen ("" = built-in), 0 = unusable file, -1 = Esc.
// `current` is the row to highlight (pending choice).
int boot_media_pick(const boot_media_t *media, const char *current,
                    char *path, size_t path_size);
// Loads a picked path; reports a failure and stores the choice on success.
int boot_media_load(const boot_media_t *media, const char *path);

#ifdef __cplusplus
}
#endif
#endif
