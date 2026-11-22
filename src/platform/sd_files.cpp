#include "sd_files.h"

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "usb_keyboard_host.h"
}

#define SD_PIN_SCK  10
#define SD_PIN_MOSI 11
#define SD_PIN_MISO 12
#define SD_PIN_CS   13
#define SD_SPI      SPI1

static int sd_ready;
static char last_error[80];
static sd_file_list_t browser_files;

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Neznámá chyba SD");
}

int sd_card_init(void) {
    if (sd_ready) return 1;

    usb_keyboard_host_task();

    pinMode(SD_PIN_CS, OUTPUT);
    digitalWrite(SD_PIN_CS, HIGH);

    SD_SPI.setRX(SD_PIN_MISO);
    SD_SPI.setCS(SD_PIN_CS);
    SD_SPI.setSCK(SD_PIN_SCK);
    SD_SPI.setTX(SD_PIN_MOSI);

    sd_ready = SD.begin(SD_PIN_CS, SPI_HALF_SPEED, SD_SPI) ? 1 : 0;
    usb_keyboard_host_task();
    if (!sd_ready) {
        SD.end(false);
        set_error("SD karta nenalezena");
    } else {
        last_error[0] = '\0';
    }
    return sd_ready;
}

const char *sd_card_last_error(void) { return last_error; }

int sd_file_entry_usable(const sd_file_entry_t *entry) {
    return entry && entry->flags == 0;
}

const char *sd_file_entry_error(const sd_file_entry_t *entry) {
    if (!entry) return "Neplatný soubor";
    if (entry->flags & SD_FILE_ENTRY_NAME_TOO_LONG)
        return "Název souboru je příliš dlouhý";
    if (entry->flags & SD_FILE_ENTRY_PATH_TOO_LONG)
        return "Cesta k souboru je příliš dlouhá";
    return "";
}

static int lower_ascii(int ch) {
    return (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch;
}

void sd_copy_name(char *dst, size_t dst_len, const char *src) {
    if (!dst_len) return;
    if (!src) src = "";
    strncpy(dst, src, dst_len - 1);
    dst[dst_len - 1] = '\0';
}

int sd_name_compare(const char *a, const char *b) {
    while (*a && *b) {
        int ca = lower_ascii((unsigned char)*a);
        int cb = lower_ascii((unsigned char)*b);
        if (ca != cb) return ca - cb;
        ++a;
        ++b;
    }
    return lower_ascii((unsigned char)*a) - lower_ascii((unsigned char)*b);
}

const char *sd_base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

int sd_is_hidden_name(const char *path) {
    return sd_base_name(path)[0] == '.';
}

int sd_has_extension(const char *name, const char *ext) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    const char *p = dot + 1;
    while (*p && *ext) {
        if (lower_ascii((unsigned char)*p) != *ext) return 0;
        ++p;
        ++ext;
    }
    return *p == '\0' && *ext == '\0';
}

// ext může nést víc přípon oddělených čárkou ("pmd,ptp").
static int has_any_extension(const char *name, const char *exts) {
    char ext[8];
    while (*exts) {
        size_t len = strcspn(exts, ",");
        if (len < sizeof ext) {
            memcpy(ext, exts, len);
            ext[len] = '\0';
            if (sd_has_extension(name, ext)) return 1;
        }
        exts += len;
        if (*exts == ',') ++exts;
    }
    return 0;
}

void sd_join_path(char *dst, size_t dst_len, const char *dir,
                  const char *name) {
    if (name[0] == '/')
        sd_copy_name(dst, dst_len, name);
    else
        snprintf(dst, dst_len, "%s/%s", dir, name);
}

int sd_read_exact(File &file, uint8_t *dst, size_t len) {
    size_t done = 0;
    while (done < len) {
        int got = file.read(dst + done, len - done);
        if (got <= 0) return 0;
        done += (size_t)got;
        usb_keyboard_host_task();
    }
    return 1;
}

// The shown name, derived from the path: entries move while sorting, so
// their `name` pointers are set only afterwards.
static const char *entry_name(const sd_file_entry_t *e) {
    return e->flags ? e->path : sd_base_name(e->path);
}

static int compare_entry(const void *ap, const void *bp) {
    return sd_name_compare(entry_name((const sd_file_entry_t *)ap),
                           entry_name((const sd_file_entry_t *)bp));
}

int sd_file_list_scan(sd_file_list_t *list) {
    list->count = 0;
    if (!sd_card_init()) return 0;

    File dir = SD.open(list->dir);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        char message[sizeof last_error];
        snprintf(message, sizeof message, "Chybí adresář %s", list->dir);
        set_error(message);
        return 0;
    }

    int needed = 0;
    while (needed < SD_FILE_LIST_MAX) {
        File file = dir.openNextFile();
        if (!file) break;
        const char *name = file.name();
        if (!file.isDirectory() && !sd_is_hidden_name(name) &&
            has_any_extension(name, list->ext))
            ++needed;
        file.close();
        usb_keyboard_host_task();
    }
    dir.close();

    if (needed > list->capacity) {
        sd_file_entry_t *entries = (sd_file_entry_t *)calloc(
            (size_t)needed, sizeof *entries);
        if (!entries) {
            set_error("Málo RAM pro seznam souborů");
            return 0;
        }
        free(list->entries);
        list->entries = entries;
        list->capacity = needed;
    }
    if (!needed) {
        last_error[0] = '\0';
        return 1;
    }

    dir = SD.open(list->dir);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        set_error("Adresář během čtení zmizel");
        return 0;
    }

    while (list->count < needed) {
        File file = dir.openNextFile();
        if (!file) break;

        const char *name = file.name();
        if (!file.isDirectory() && !sd_is_hidden_name(name) &&
            has_any_extension(name, list->ext)) {
            sd_file_entry_t *entry = &list->entries[list->count++];
            memset(entry, 0, sizeof *entry);
            const char *base = sd_base_name(name);
            if (strlen(base) >= SD_FILE_NAME_MAX)
                entry->flags |= SD_FILE_ENTRY_NAME_TOO_LONG;
            size_t path_len = name[0] == '/'
                            ? strlen(name)
                            : strlen(list->dir) + 1u + strlen(name);
            if (path_len >= sizeof entry->path)
                entry->flags |= SD_FILE_ENTRY_PATH_TOO_LONG;
            if (entry->flags) {
                // Unusable: keep only the marked name for the menus.
                char shown[SD_FILE_NAME_MAX];
                snprintf(shown, sizeof shown, "! %s", base);
                sd_copy_name(entry->path, sizeof entry->path, shown);
            } else {
                sd_join_path(entry->path, sizeof entry->path, list->dir, name);
            }
            entry->size = file.size();
        }

        file.close();
        usb_keyboard_host_task();
    }
    dir.close();

    if (list->count > 1)
        qsort(list->entries, (size_t)list->count, sizeof list->entries[0],
              compare_entry);
    for (int i = 0; i < list->count; ++i)
        list->entries[i].name = entry_name(&list->entries[i]);
    last_error[0] = '\0';
    return 1;
}

const sd_file_entry_t *sd_file_list_get(const sd_file_list_t *list,
                                        int index) {
    if (!list->entries || index < 0 || index >= list->count) return NULL;
    return &list->entries[index];
}

void sd_file_list_free(sd_file_list_t *list) {
    free(list->entries);
    list->entries = NULL;
    list->count = 0;
    list->capacity = 0;
}

int sd_file_browser_scan(const char *dir, const char *ext) {
    sd_file_list_free(&browser_files);
    browser_files.dir = dir;
    browser_files.ext = ext;
    return sd_file_list_scan(&browser_files);
}

int sd_file_browser_count(void) { return browser_files.count; }

const sd_file_entry_t *sd_file_browser_get(int index) {
    return sd_file_list_get(&browser_files, index);
}

void sd_file_browser_release(void) { sd_file_list_free(&browser_files); }
