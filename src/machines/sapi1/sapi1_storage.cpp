#include "sapi1.h"
#include "../../platform/usb_keyboard_host.h"
#include <SD.h>
#ifdef RASPIM8
#include <circle/new.h>
#else
#include <new>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct tape_reader_t {
    File file;
    uint32_t cache_at;
    unsigned cache_size;
    bool validating;
    uint8_t cache[512];
    tape_reader_t() : cache_at(0), cache_size(0), validating(true) {}
};

struct sapi1_storage_t {
    tape_reader_t *tape;
    char tape_path[SD_FILE_PATH_MAX];
    char error[96];
    sapi1_storage_t() : tape(NULL) { tape_path[0] = error[0] = 0; }
};
static sapi1_storage_t *storage;

template<class T> static T *allocate_object(void) {
    void *memory = malloc(sizeof(T));
    return memory ? new (memory) T : NULL;
}

template<class T> static void free_object(T *object) {
    if (object) { object->~T(); free(object); }
}

static int ensure_storage(void) {
    if (!storage) storage = allocate_object<sapi1_storage_t>();
    return storage != NULL;
}

static int fail(const char *message) {
    if (storage) snprintf(storage->error, sizeof storage->error, "%s", message);
    return 0;
}

const char *sapi1_storage_error(void) {
    return storage ? storage->error : "Not enough memory for SAPI-1 storage";
}

const char *sapi1_storage_tape_name(void) {
    return storage && storage->tape_path[0] ? sd_base_name(storage->tape_path) : "Empty";
}

void sapi1_release(void) {
    if (storage) {
        if (storage->tape) { storage->tape->file.close(); free_object(storage->tape); }
        free_object(storage);
        storage = NULL;
    }
    if (sapi1) {
        for (unsigned i = 0; i < 5; ++i)
            if (sapi1->rom[i].owned) free((void *)sapi1->rom[i].data);
        free(sapi1);
        sapi1 = NULL;
    }
}

int sapi1_storage_apply(const sapi1_config_t *c) {
    if (!ensure_storage() || !sapi1_allocate()) return 0;
    storage->error[0] = 0;
    if (!sapi1_config_validate(c, storage->error, sizeof storage->error)) return 0;
    sapi1_rom_image_t images[5] = {};
    int success = 1;
    for (unsigned i = 0; i < 5 && success; ++i) {
        const sapi1_rom_ref_t *ref = &c->rom[i];
        unsigned capacity = i == 0 && !c->jpr_rom_8k ? 4096 : 8192;
        if (!ref->source) continue;
        const uint8_t *builtin = NULL;
        if (ref->source == SAPI1_ROM_BASIC) builtin = sapi1_basic_rom;
        else if (ref->source == SAPI1_ROM_MIKOS) builtin = sapi1_mikos_rom;
        else if (ref->source == SAPI1_ROM_BASIC_1K) builtin = sapi1_basic_1k_rom;
        if (builtin) {
            // The CPU fetches most opcodes from these ROMs; an SRAM copy avoids
            // an XIP flash read per byte. Short on heap, run from flash.
            if (sapi1->rom[i].owned && sapi1->rom[i].data &&
                sapi1->config.rom[i].source == ref->source) {
                images[i] = sapi1->rom[i];
                continue;
            }
            uint8_t *copy = (uint8_t *)malloc(4096);
            if (copy) memcpy(copy, builtin, 4096);
            images[i].data = copy ? copy : builtin;
            images[i].size = 4096;
            images[i].owned = copy != NULL;
            continue;
        }
        if (sapi1->rom[i].data && sapi1->rom[i].size <= capacity &&
            sapi1->config.rom[i].source == SAPI1_ROM_SD &&
            !strcmp(ref->path, sapi1->config.rom[i].path)) {
            images[i] = sapi1->rom[i];
            continue;
        }
        if (!sd_card_init()) { success = fail(sd_card_last_error()); break; }
        File file = SD.open(ref->path, FILE_READ);
        if (!file || file.isDirectory()) {
            success = fail("Cannot open selected ROM");
            continue;
        }
        unsigned length = (unsigned)file.size();
        if (!length || length > capacity) {
            success = fail(i ? "REM-1 row ROM must be 1..8192 B" : "ROM exceeds JPR-1 decode window");
            file.close(); continue;
        }
        unsigned allocated = (length + 1023) & ~1023u;
        uint8_t *data = (uint8_t *)malloc(allocated);
        if (!data) { success = fail("Not enough RAM for ROM image"); file.close(); continue; }
        memset(data, 0xff, allocated);
        images[i].data = data;
        images[i].size = (uint16_t)allocated;
        images[i].owned = 1;
        if (!sd_read_exact(file, data, length)) success = fail("ROM read failed; setup unchanged");
        file.close();
    }
    if (success) success = sapi1_commit(c, images);
    if (!success) {
        for (unsigned i = 0; i < 5; ++i)
            if (images[i].owned && images[i].data != sapi1->rom[i].data) free((void *)images[i].data);
        if (!storage->error[0]) fail("Cannot apply SAPI-1 configuration");
    }
    return success;
}

/* CPU-core tape playback: bounded cached SD reads; no USB-host polling here.
 * Validation and file replacement happen on the menu core while emulation is paused. */
static int tape_read(void *ctx, uint32_t offset, uint8_t *dst, size_t size) {
    tape_reader_t *reader = (tape_reader_t *)ctx;
    while (size) {
        if (offset < reader->cache_at || offset - reader->cache_at >= reader->cache_size) {
            reader->cache_at = offset & ~511u;
            if (!reader->file.seek(reader->cache_at)) return 0;
            uint32_t length = reader->file.size();
            if (reader->cache_at >= length) return 0;
            unsigned wanted = length - reader->cache_at;
            if (wanted > sizeof reader->cache) wanted = sizeof reader->cache;
            reader->cache_size = 0;
            while (reader->cache_size < wanted) {
                int got = reader->file.read(reader->cache + reader->cache_size, wanted - reader->cache_size);
                if (got <= 0) { reader->cache_size = 0; return 0; }
                reader->cache_size += (unsigned)got;
                if (reader->validating) usb_keyboard_host_task();
            }
        }
        unsigned index = offset - reader->cache_at;
        if (index >= reader->cache_size) return 0;
        unsigned n = reader->cache_size - index;
        if (!n) return 0;
        if (n > size) n = (unsigned)size;
        memcpy(dst, reader->cache + index, n);
        dst += n; offset += n; size -= n;
    }
    return 1;
}

int sapi1_storage_mount(const char *path) {
    if (!ensure_storage()) return 0;
    storage->error[0] = 0;
    if (!path || !path[0]) {
        sapi1_tape_eject();
        if (storage->tape) { storage->tape->file.close(); free_object(storage->tape); storage->tape = NULL; }
        storage->tape_path[0] = 0;
        return 1;
    }
    if (strlen(path) >= sizeof storage->tape_path) return fail("Tape path is too long");
    if (!sd_card_init()) return fail(sd_card_last_error());
    tape_reader_t *candidate = allocate_object<tape_reader_t>();
    if (!candidate) return fail("Not enough memory for tape buffer");
    candidate->file = SD.open(path, FILE_READ);
    if (!candidate->file || candidate->file.isDirectory() ||
        !sapi1_tape_attach(tape_read, candidate, (uint32_t)candidate->file.size())) {
        candidate->file.close(); free_object(candidate);
        return fail("Invalid or unreadable S1T; tape unchanged");
    }
    if (storage->tape) { storage->tape->file.close(); free_object(storage->tape); }
    storage->tape = candidate;
    candidate->validating = false;
    sd_copy_name(storage->tape_path, sizeof storage->tape_path, path);
    return 1;
}

int sapi1_storage_load_config(sapi1_config_t *config) {
    if (!ensure_storage()) return 0;
    storage->error[0] = 0;
    if (!sd_card_init()) return 0;
    const char *path = SD.exists("/sapi1/setup.cfg") ? "/sapi1/setup.cfg" : "/sapi1/setup.bak";
    if (!SD.exists(path)) return 0;
    File file = SD.open(path, FILE_READ);
    size_t size = file ? (size_t)file.size() : 0;
    uint8_t *data = size && size <= sizeof(sapi1_config_t) + 64 ? (uint8_t *)malloc(size) : NULL;
    int ok = data && sd_read_exact(file, data, size) && sapi1_config_decode(config, data, size);
    free(data); file.close();
    return ok ? 1 : fail("Saved configuration is invalid or unreadable");
}

int sapi1_storage_save_config(const sapi1_config_t *config) {
    if (!ensure_storage()) return 0;
    storage->error[0] = 0;
    if (!sd_card_init()) return fail(sd_card_last_error());
    size_t capacity = sizeof(sapi1_config_t) + 64;
    uint8_t *data = (uint8_t *)malloc(capacity);
    size_t size = data ? sapi1_config_encode(config, data, capacity) : 0;
    if (!size) { free(data); return fail("Cannot encode configuration"); }
    if (!SD.exists("/sapi1") && !SD.mkdir("/sapi1")) { free(data); return fail("Cannot create /sapi1"); }
    const char *temp = "/sapi1/setup.tmp", *final = "/sapi1/setup.cfg", *backup = "/sapi1/setup.bak";
    if (SD.exists(temp) && !SD.remove(temp)) { free(data); return fail("Cannot replace temporary configuration"); }
    File file = SD.open(temp, FILE_WRITE);
    size_t written = 0;
    while (file && written < size) {
        size_t n = file.write(data + written, size - written);
        if (!n) break;
        written += n;
        usb_keyboard_host_task();
    }
    int ok = file && written == size;
    file.flush(); file.close(); free(data);
    if (!ok) return fail("Configuration write failed");
    /* Read back and validate before moving the previous setup out of the way. */
    file = SD.open(temp, FILE_READ);
    data = (uint8_t *)malloc(size);
    sapi1_config_t decoded;
    ok = data && file && file.size() == size && sd_read_exact(file, data, size) &&
         sapi1_config_decode(&decoded, data, size);
    free(data); file.close();
    if (!ok) return fail("Configuration verification failed");
    if (SD.exists(backup) && !SD.remove(backup)) return fail("Cannot replace configuration backup");
    int existed = SD.exists(final);
    if (existed && !SD.rename(final, backup)) return fail("Cannot back up configuration");
    if (!SD.rename(temp, final)) {
        if (existed) SD.rename(backup, final);
        return fail("Cannot publish saved configuration");
    }
    return 1;
}
