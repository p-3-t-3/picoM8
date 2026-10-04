#include "pmd85_storage.h"

#include <SD.h>
#include "sd_files.h"
#include <stdio.h>
#include <string.h>

extern "C" {
#include "pmd85.h"
#include "pmd85_module.h"
#include "pmd85_tape.h"
}

#define MONITOR_BUILTIN_NAME "vestavěný MONIT 1"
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

static int valid_media(pmd85_media_t media) {
    return media >= 0 && media < PMD85_MEDIA_COUNT;
}

// 1 = nahráno, 0 = chyba (text v last_error), -1 = soubor neexistuje.
static int load_monitor_file(const char *path) {
    File file = SD.open(path, FILE_READ);
    if (!file) return -1;
    if (file.size() != PMD85_MONITOR_SIZE) {
        file.close();
        set_error("Monitor PMD 85 má špatnou velikost");
        return 0;
    }

    // Čte se po blocích rovnou do monitoru; při chybě se vrátí vestavěný.
    uint8_t buf[512];
    uint32_t pos = 0;
    while (pos < PMD85_MONITOR_SIZE) {
        size_t want = PMD85_MONITOR_SIZE - pos;
        if (want > sizeof buf) want = sizeof buf;
        if (!sd_read_exact(file, buf, want)) {
            file.close();
            pmd85_load_builtin_monitor();
            media_path[PMD85_MEDIA_MONITOR][0] = '\0';
            set_error("Monitor PMD 85 nelze přečíst");
            return 0;
        }
        pmd85_monitor_write((uint16_t)pos, buf, (uint32_t)want);
        pos += (uint32_t)want;
    }

    file.close();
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

int pmd85_storage_load_boot_assets(void) {
    pmd85_load_builtin_monitor();
    pmd85_module_eject();
    pmd85_tape_eject();
    for (int m = 0; m < PMD85_MEDIA_COUNT; ++m) media_path[m][0] = '\0';
    last_error[0] = '\0';

    // Chybějící karta není chyba, PMD 85 má vestavěný monitor.
    if (!sd_card_init()) return 1;

    char path[SD_FILE_PATH_MAX];
    sd_join_path(path, sizeof path, PMD85_SD_ROM_DIR, "monit1.rom");
    load_monitor_file(path);

    sd_join_path(path, sizeof path, PMD85_SD_MODULE_DIR, "basic1.rmm");
    load_module_file(path);
    return last_error[0] == '\0';
}

const char *pmd85_storage_last_error(void) { return last_error; }

const char *pmd85_storage_path(pmd85_media_t media) {
    return valid_media(media) ? media_path[media] : "";
}

const char *pmd85_storage_name(pmd85_media_t media) {
    const char *path = pmd85_storage_path(media);
    if (path[0]) return sd_base_name(path);
    switch (media) {
    case PMD85_MEDIA_MONITOR: return MONITOR_BUILTIN_NAME;
    case PMD85_MEDIA_TAPE: return TAPE_NONE_NAME;
    default: return MODULE_NONE_NAME;
    }
}

int pmd85_storage_scan(pmd85_media_t media) {
    if (!valid_media(media)) return 0;
    if (!sd_file_browser_scan(media_dir[media], media_ext[media])) {
        set_error(sd_card_last_error());
        return 0;
    }
    return 1;
}

int pmd85_storage_count(pmd85_media_t media) {
    return valid_media(media) ? sd_file_browser_count() : 0;
}

const sd_file_entry_t *pmd85_storage_entry(pmd85_media_t media, int index) {
    return valid_media(media) ? sd_file_browser_get(index)
                              : NULL;
}

void pmd85_storage_release(pmd85_media_t media) {
    if (valid_media(media)) sd_file_browser_release();
}

int pmd85_storage_load(pmd85_media_t media, const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        if (media == PMD85_MEDIA_MONITOR) pmd85_load_builtin_monitor();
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
    case PMD85_MEDIA_MONITOR: result = load_monitor_file(path); break;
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
