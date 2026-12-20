#include "pmd85_storage.h"

#include <SD.h>
#include "sd_files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "pmd85.h"
#include "pmd85_module.h"
#include "pmd85_tape.h"
}

#define MODULE_NONE_NAME     "žádný"
#define TAPE_NONE_NAME       "bez kazety"

static char last_error[80];

// Co je zrovna nahrané; prázdná cesta = vestavěný monitor / bez modulu.
static char media_path[PMD85_MEDIA_COUNT][SD_FILE_PATH_MAX];

static const char *const media_dir[PMD85_MEDIA_COUNT] = {
    PMD85_SD_ROM_DIR, PMD85_SD_MODULE_DIR, PMD85_SD_TAPE_DIR
};
static const char *const media_ext[PMD85_MEDIA_COUNT] = {
    "rom", "rmm,mrm", "pmd,ptp"
};

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Chyba SD");
}

// Mato keeps its 16 KB ROMs apart from the PMD 85 monitors; modules and
// tapes are PMD 85 ones on both.
static const char *monitor_dir(pmd85_variant_id_t id) {
    return id == PMD85_VARIANT_MATO ? PMD85_SD_MATO_ROM_DIR : PMD85_SD_ROM_DIR;
}

static int valid_media(pmd85_media_t media) {
    return media >= 0 && media < PMD85_MEDIA_COUNT;
}

// 1 = nahráno, 0 = chyba (text v last_error), -1 = soubor neexistuje.
static int load_monitor_file(const char *path, const pmd85_variant_t *variant) {
    File file = SD.open(path, FILE_READ);
    if (!file) return -1;
    if (file.size() != variant->monitor_size) {
        file.close();
        set_error(variant->id == PMD85_VARIANT_MATO ? "ROM Maťa musí mít 16 kB"
                                                    : "Monitor PMD 85 má špatnou velikost");
        return 0;
    }

    // Stage the image so a failed read/model change preserves the old ROM.
    uint8_t *image = (uint8_t *)malloc(variant->monitor_size);
    if (!image) {
        file.close();
        set_error("Not enough RAM to load the PMD monitor");
        return 0;
    }
    int ok = sd_read_exact(file, image, variant->monitor_size);
    file.close();
    if (!ok) {
        free(image);
        set_error("Monitor PMD 85 nelze přečíst");
        return 0;
    }
    pmd85_take_monitor(image, variant->monitor_size);
    sd_copy_name(media_path[PMD85_MEDIA_MONITOR], SD_FILE_PATH_MAX, path);
    return 1;
}

// Modul zůstává na SD a čte se až na povel monitoru (pmd85_module.cpp).
static int load_module_file(const char *path) {
    media_path[PMD85_MEDIA_MODULE][0] = '\0';
    if (!SD.exists(path)) {
        pmd85_module_eject();
        return -1;
    }
    const char *error = pmd85_module_insert(path);
    if (error) {
        set_error(error);
        return 0;
    }
    sd_copy_name(media_path[PMD85_MEDIA_MODULE], SD_FILE_PATH_MAX, path);
    return 1;
}

int pmd85_storage_load_model(pmd85_variant_id_t id) {
    last_error[0] = '\0';
    const pmd85_variant_t *variant = pmd85_variant_get(id);
    if (!variant) {
        set_error("Unknown PMD model");
        return 0;
    }
    char path[SD_FILE_PATH_MAX];
    sd_join_path(path, sizeof path, monitor_dir(id), variant->monitor_file);
    const int card = sd_card_init();
    const int result = card ? load_monitor_file(path, variant) : -1;
    if (result == 0) return 0;
    if (result < 0) {
        if (!pmd85_load_builtin_monitor(id)) {
            snprintf(last_error, sizeof last_error, "Required monitor: %s (%u bytes)",
                     variant->monitor_file, (unsigned)variant->monitor_size);
            return 0;
        }
        media_path[PMD85_MEDIA_MONITOR][0] = '\0';
    }

    pmd85_select_variant(id);
    media_path[PMD85_MEDIA_MODULE][0] = '\0';
    pmd85_module_eject();
    if (card && variant->module_file) {
        sd_join_path(path, sizeof path, PMD85_SD_MODULE_DIR, variant->module_file);
        load_module_file(path); // Optional; an error still leaves a valid monitor.
    }
    return 1;
}

int pmd85_storage_load_boot_assets(void) {
    if (!pmd85_storage_load_model(pmd85_current_variant()->id)) return 0;
    pmd85_tape_eject();
    media_path[PMD85_MEDIA_TAPE][0] = '\0';
    return 1;
}

const char *pmd85_storage_last_error(void) { return last_error; }

const char *pmd85_storage_path(pmd85_media_t media) {
    return valid_media(media) ? media_path[media] : "";
}

const char *pmd85_storage_name(pmd85_media_t media) {
    const char *path = pmd85_storage_path(media);
    if (path[0]) return sd_base_name(path);
    switch (media) {
    case PMD85_MEDIA_MONITOR:
        return pmd85_builtin_monitor_name(pmd85_current_variant()->id);
    case PMD85_MEDIA_TAPE: return TAPE_NONE_NAME;
    default: return MODULE_NONE_NAME;
    }
}

const char *pmd85_storage_dir(pmd85_media_t media) {
    if (media == PMD85_MEDIA_MONITOR) return monitor_dir(pmd85_current_variant()->id);
    return valid_media(media) ? media_dir[media] : "";
}

const char *pmd85_storage_ext(pmd85_media_t media) {
    return valid_media(media) ? media_ext[media] : "";
}

int pmd85_storage_load(pmd85_media_t media, const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        if (media == PMD85_MEDIA_MONITOR) {
            if (!pmd85_load_builtin_monitor(pmd85_current_variant()->id)) {
                set_error("This PMD model requires its SD monitor ROM");
                return 0;
            }
        }
        else if (media == PMD85_MEDIA_MODULE) pmd85_module_eject();
        else if (media == PMD85_MEDIA_TAPE) pmd85_tape_eject();
        else return 0;
        media_path[media][0] = '\0';
        return 1;
    }

    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return 0;
    }

    int result;
    switch (media) {
    case PMD85_MEDIA_MONITOR:
        result = load_monitor_file(path, pmd85_current_variant()); break;
    case PMD85_MEDIA_MODULE:  result = load_module_file(path); break;
    case PMD85_MEDIA_TAPE: {
        const char *error = pmd85_tape_insert(path);
        media_path[media][0] = '\0';
        if (error) {
            set_error(error);
            return 0;
        }
        sd_copy_name(media_path[media], SD_FILE_PATH_MAX, path);
        return 1;
    }
    default: return 0;
    }
    if (result < 0) set_error("Soubor nelze otevřít");
    return result > 0;
}
