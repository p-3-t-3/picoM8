#include "bin_files.h"

#include <SD.h>
#include "sd_files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "ondra.h"
#include "usb_keyboard_host.h"
}

typedef struct {
    int blocks;
    int has_start;
    uint16_t start;
} bin_info_t;

static char last_error[80];
static int last_started;
static uint16_t last_start;
static int last_blocks;

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Neznama chyba BIN");
}

static int read_exact(File &file, uint8_t *dst, size_t len) {
    return sd_read_exact(file, dst, len);
}

static int read_u8(File &file, uint8_t *value) {
    return read_exact(file, value, 1);
}

static int read_u16(File &file, uint16_t *value) {
    uint8_t b[2];
    if (!read_exact(file, b, sizeof b)) return 0;
    *value = (uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

static int validate_bin(File &file, bin_info_t *info) {
    memset(info, 0, sizeof *info);
    uint32_t pos = 0;
    uint32_t total = file.size();

    while (pos < total) {
        uint8_t type;
        if (!read_u8(file, &type)) {
            set_error("Neocekavany konec BIN");
            return 0;
        }
        ++pos;

        if (type == 0x01) {
            uint16_t addr;
            uint16_t len;
            if (!read_u16(file, &addr) || !read_u16(file, &len)) {
                set_error("Neocekavany konec hlavicky bloku");
                return 0;
            }
            pos += 4;
            if ((uint32_t)addr + (uint32_t)len > 0x10000u) {
                set_error("BIN blok presahuje RAM");
                return 0;
            }
            if (pos + len > total) {
                set_error("BIN blok je kratsi nez hlavicka");
                return 0;
            }
            pos += len;
            if (!file.seek(pos)) {
                set_error("BIN nelze cist");
                return 0;
            }
            usb_keyboard_host_task();
            ++info->blocks;
        } else if (type == 0x02) {
            if (!read_u16(file, &info->start)) {
                set_error("Neocekavany konec start bloku");
                return 0;
            }
            info->has_start = 1;
            return 1;
        } else {
            set_error("Neznamy typ BIN bloku");
            return 0;
        }
    }

    if (info->blocks > 0) return 1;
    set_error("Prazdny BIN");
    return 0;
}

static int apply_bin(File &file, const bin_info_t *info) {
    if (!file.seek(0)) {
        set_error("BIN nelze cist");
        return 0;
    }

    uint8_t buf[128];
    uint32_t pos = 0;
    uint32_t total = file.size();
    ondra_map_ram();

    while (pos < total) {
        uint8_t type;
        if (!read_u8(file, &type)) {
            set_error("Neocekavany konec BIN");
            return 0;
        }
        ++pos;

        if (type == 0x01) {
            uint16_t addr;
            uint16_t len;
            if (!read_u16(file, &addr) || !read_u16(file, &len)) {
                set_error("Neocekavany konec hlavicky bloku");
                return 0;
            }
            pos += 4;

            uint16_t done = 0;
            while (done < len) {
                size_t want = (size_t)(len - done);
                if (want > sizeof buf) want = sizeof buf;
                if (!read_exact(file, buf, want)) {
                    set_error("Chyba pri cteni BIN bloku");
                    return 0;
                }
                ondra_write_ram((uint16_t)(addr + done), buf, want);
                done = (uint16_t)(done + want);
            }
            pos += len;
        } else if (type == 0x02) {
            uint16_t start;
            if (!read_u16(file, &start)) {
                set_error("Neocekavany konec start bloku");
                return 0;
            }
            ondra_jump(start);
            return 1;
        } else {
            set_error("Neznamy typ BIN bloku");
            return 0;
        }
    }

    return !info->has_start;
}

void ondra_bin_files_init(void) {
    if (sd_file_browser_scan("/ondra/bins", "bin")) last_error[0] = '\0';
    else set_error(sd_card_last_error());
}

int ondra_bin_file_count(void) { return sd_file_browser_count(); }

const char *ondra_bin_file_name(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->name : "";
}

const char *ondra_bin_file_path(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->path : "";
}

uint32_t ondra_bin_file_size(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->size : 0;
}

void ondra_bin_files_release(void) { sd_file_browser_release(); }

int ondra_bin_file_load(const char *path) {
    last_started = 0;
    last_start = 0;
    last_blocks = 0;
    if (!path || !path[0]) {
        set_error("Neplatna cesta BIN");
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        set_error("BIN nelze otevrit");
        return 0;
    }

    bin_info_t info;
    int ok = validate_bin(file, &info);
    if (ok) ok = apply_bin(file, &info);
    file.close();

    if (!ok) return 0;
    last_started = info.has_start;
    last_start = info.start;
    last_blocks = info.blocks;
    last_error[0] = '\0';
    return 1;
}

int ondra_bin_file_last_started(void) { return last_started; }
uint16_t ondra_bin_file_last_start(void) { return last_start; }
int ondra_bin_file_last_blocks(void) { return last_blocks; }
const char *ondra_bin_file_last_error(void) { return last_error; }
