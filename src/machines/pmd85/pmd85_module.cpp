#include "pmd85_module.h"

#include <SD.h>
#include "sd_files.h"

#define WINDOW_SIZE 4096u

static File module_file;
static int module_open;
static uint32_t module_size;

static uint8_t window[WINDOW_SIZE];
static uint32_t window_start;
static uint32_t window_len;         // 0 = okno neplatné

uint8_t pmd85_module_byte(uint32_t offset) {
    if (!module_open || offset >= module_size) return 0xff;

    if (offset < window_start || offset - window_start >= window_len) {
        window_start = offset & ~(WINDOW_SIZE - 1u);
        window_len = 0;
        if (!module_file.seek(window_start)) return 0xff;
        int got = module_file.read(window, WINDOW_SIZE);
        if (got <= 0) return 0xff;
        window_len = (uint32_t)got;
        if (offset - window_start >= window_len) return 0xff;
    }
    return window[offset - window_start];
}

void pmd85_module_eject(void) {
    if (module_open) module_file.close();
    module_open = 0;
    module_size = 0;
    window_start = 0;
    window_len = 0;
}

const char *pmd85_module_insert(const char *path) {
    pmd85_module_eject();
    if (!sd_card_init()) return sd_card_last_error();

    module_file = SD.open(path, FILE_READ);
    if (!module_file) return "Soubor nelze otevřít";
    module_size = module_file.size();
    if (module_size == 0) {
        module_file.close();
        return "Prázdný ROM modul";
    }
    if (module_size > PMD85_MODULE_PAGE * PMD85_MODULE_MAX_PAGES) {
        module_file.close();
        module_size = 0;
        return "ROM modul je větší než 8 MB";
    }
    module_open = 1;
    return NULL;
}
