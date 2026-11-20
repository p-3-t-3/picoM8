// settings.cpp — remembered choices in /picom8/settings.cfg (see settings.h).
// The file is a few hundred bytes, so every call reads it whole into a
// temporary heap buffer; nothing stays resident in SRAM.
#include "settings.h"
#include "sd_files.h"

#include <SD.h>
#include <stdlib.h>
#include <string.h>

#define SETTINGS_DIR  "/picom8"
#define SETTINGS_FILE "/picom8/settings.cfg"
#define SETTINGS_TEMP "/picom8/settings.tmp"
#define SETTINGS_MAX  2048u

// Returns a NUL-terminated copy of the file (empty when missing), or NULL.
static char *read_all(void) {
    if (!sd_card_init()) return NULL;
    char *text = (char *)malloc(SETTINGS_MAX + 1);
    if (!text) return NULL;
    text[0] = 0;
    if (!SD.exists(SETTINGS_FILE)) return text;
    File file = SD.open(SETTINGS_FILE, FILE_READ);
    size_t size = file ? (size_t)file.size() : 0;
    if (size > SETTINGS_MAX || (size && !sd_read_exact(file, (uint8_t *)text, size)))
        size = 0;
    if (file) file.close();
    text[size] = 0;
    return text;
}

// Finds "key=" at a line start; returns the value start and its length.
static const char *find(const char *text, const char *key, size_t *length) {
    size_t key_len = strlen(key);
    for (const char *line = text; *line;) {
        const char *end = strchr(line, '\n');
        size_t line_len = end ? (size_t)(end - line) : strlen(line);
        if (line_len > key_len && !strncmp(line, key, key_len) && line[key_len] == '=') {
            *length = line_len - key_len - 1;
            if (*length && line[line_len - 1] == '\r') --*length;
            return line + key_len + 1;
        }
        line += line_len + (end != NULL);
    }
    return NULL;
}

int picom8_setting_get(const char *key, char *value, size_t size) {
    if (size) value[0] = 0;
    char *text = read_all();
    if (!text) return 0;
    size_t length = 0;
    const char *found = find(text, key, &length);
    if (found && size) {
        if (length >= size) length = size - 1;
        memcpy(value, found, length);
        value[length] = 0;
    }
    free(text);
    return found != NULL;
}

static int write_all(const char *text, size_t size) {
    if (!SD.exists(SETTINGS_DIR) && !SD.mkdir(SETTINGS_DIR)) return 0;
    if (SD.exists(SETTINGS_TEMP)) SD.remove(SETTINGS_TEMP);
    File file = SD.open(SETTINGS_TEMP, FILE_WRITE);
    if (!file) return 0;
    size_t written = size ? file.write((const uint8_t *)text, size) : 0;
    file.flush();
    file.close();
    if (written != size) return 0;
    if (SD.exists(SETTINGS_FILE) && !SD.remove(SETTINGS_FILE)) return 0;
    return SD.rename(SETTINGS_TEMP, SETTINGS_FILE);
}

void picom8_setting_set(const char *key, const char *value) {
    if (!key || !key[0] || strchr(key, '=') || strchr(key, '\n')) return;
    if (!value) value = "";
    if (strchr(value, '\n')) return;
    char *text = read_all();
    if (!text) return;
    size_t length = 0;
    const char *found = find(text, key, &length);
    size_t value_len = strlen(value);
    if (found && length == value_len && !memcmp(found, value, length)) {
        free(text);             // unchanged: spare the card
        return;
    }
    char *out = (char *)malloc(SETTINGS_MAX + 1);
    if (!out) { free(text); return; }
    size_t size = 0;
    // Copy every other line, then append the new one.
    for (const char *line = text; *line;) {
        const char *end = strchr(line, '\n');
        size_t line_len = end ? (size_t)(end - line) : strlen(line);
        size_t key_len = strlen(key);
        int same = line_len > key_len && !strncmp(line, key, key_len) && line[key_len] == '=';
        if (!same && line_len && size + line_len + 1 <= SETTINGS_MAX) {
            memcpy(out + size, line, line_len);
            size += line_len;
            out[size++] = '\n';
        }
        line += line_len + (end != NULL);
    }
    size_t key_len = strlen(key);
    if (size + key_len + value_len + 2 <= SETTINGS_MAX) {
        memcpy(out + size, key, key_len); size += key_len;
        out[size++] = '=';
        memcpy(out + size, value, value_len); size += value_len;
        out[size++] = '\n';
        write_all(out, size);
    }
    free(out);
    free(text);
}
