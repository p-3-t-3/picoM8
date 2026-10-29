#include "builtin_roms.h"

#include <SD.h>
#include "sd_files.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SD_ROM_DIR       "/ondra/roms"
#define SD_ROM_MAX       SD_FILE_LIST_MAX
#define SD_ROM_NAME_MAX  SD_FILE_NAME_MAX
#define SD_ROM_PATH_MAX  SD_FILE_PATH_MAX

extern "C" {
#include "cart_flash.h"
#include "usb_keyboard_host.h"
#include "vga.h"

extern const uint8_t ondra_tesla_v5_a[];
extern const int ondra_tesla_v5_a_len;
extern const uint8_t ondra_tesla_v5_b[];
extern const int ondra_tesla_v5_b_len;
}

typedef struct {
    char name[SD_ROM_NAME_MAX];
    char path_a[SD_ROM_PATH_MAX];
    char path_b[SD_ROM_PATH_MAX];
    int len_a;
    int len_b;
    uint8_t has_a;
    uint8_t has_b;
} sd_rom_entry_t;

typedef struct {
    File file_a;
    File file_b;
    const sd_rom_entry_t *entry;
    uint32_t pos;
} sd_rom_reader_t;

static ondra_rom_profile_t fallback_profile;
static ondra_rom_profile_t profiles[SD_ROM_MAX];
// Allocate only the profiles actually discovered. Reserving all 64 entries
// needs about 15 KB, which may not fit beside Ondra's video snapshots.
static sd_rom_entry_t *sd_roms;
static int sd_rom_num;
static int profile_num;
static char last_error[80];

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Neznama chyba");
}

static int valid_rom_size(int len) {
    return len == 0x0800 || len == 0x1000 || len == 0x2000;
}

static int lower_ascii(int ch) {
    return (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch;
}

static int ends_with_rom_ext(const char *name) {
    return sd_has_extension(name, "rom") || sd_has_extension(name, "bin");
}

static int split_rom_name(const char *file_name, char *profile_name,
                          size_t profile_name_len, char *side) {
    const char *base = sd_base_name(file_name);
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base || !ends_with_rom_ext(base)) return 0;

    size_t stem_len = (size_t)(dot - base);
    *side = 'a';
    if (stem_len >= 2 &&
        (base[stem_len - 2] == '_' || base[stem_len - 2] == '-') &&
        (lower_ascii((unsigned char)base[stem_len - 1]) == 'a' ||
         lower_ascii((unsigned char)base[stem_len - 1]) == 'b')) {
        *side = (char)lower_ascii((unsigned char)base[stem_len - 1]);
        stem_len -= 2;
    }

    if (stem_len >= profile_name_len) stem_len = profile_name_len - 1;
    memcpy(profile_name, base, stem_len);
    profile_name[stem_len] = '\0';
    return profile_name[0] != '\0';
}

static sd_rom_entry_t *find_or_add_sd_rom(const char *name) {
    for (int i = 0; i < sd_rom_num; ++i) {
        if (sd_name_compare(sd_roms[i].name, name) == 0)
            return &sd_roms[i];
    }
    if (sd_rom_num >= SD_ROM_MAX) return NULL;
    sd_rom_entry_t *grown = (sd_rom_entry_t *)realloc(
        sd_roms, (size_t)(sd_rom_num + 1) * sizeof *sd_roms);
    if (!grown) {
        set_error("Malo RAM pro seznam EPROM");
        return NULL;
    }
    sd_roms = grown;
    sd_rom_entry_t *entry = &sd_roms[sd_rom_num++];
    memset(entry, 0, sizeof *entry);
    sd_copy_name(entry->name, sizeof entry->name, name);
    return entry;
}

static int add_sd_file(const char *file_name, int len) {
    if (!valid_rom_size(len)) return 1;

    char name[SD_ROM_NAME_MAX];
    char side;
    if (!split_rom_name(file_name, name, sizeof name, &side)) return 1;

    sd_rom_entry_t *entry = find_or_add_sd_rom(name);
    if (!entry) return last_error[0] == '\0';

    char path[SD_ROM_PATH_MAX];
    sd_join_path(path, sizeof path, SD_ROM_DIR, file_name);

    if (side == 'b') {
        sd_copy_name(entry->path_b, sizeof entry->path_b, path);
        entry->len_b = len;
        entry->has_b = 1;
    } else {
        sd_copy_name(entry->path_a, sizeof entry->path_a, path);
        entry->len_a = len;
        entry->has_a = 1;
    }
    return 1;
}

static int compare_sd_rom(const void *ap, const void *bp) {
    const sd_rom_entry_t *a = (const sd_rom_entry_t *)ap;
    const sd_rom_entry_t *b = (const sd_rom_entry_t *)bp;
    return sd_name_compare(a->name, b->name);
}

static void scan_sd_roms(void) {
    free(sd_roms);
    sd_roms = NULL;
    sd_rom_num = 0;
    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return;
    }
    File dir = SD.open(SD_ROM_DIR);
    if (!dir || !dir.isDirectory()) {
        if (dir) dir.close();
        set_error("Chybi adresar /ondra/roms");
        return;
    }

    last_error[0] = '\0';
    for (;;) {
        File file = dir.openNextFile();
        if (!file) break;

        int ok = 1;
        if (!file.isDirectory()) {
            int len = (int)file.size();
            const char *name = file.name();
            if (!sd_is_hidden_name(name))
                ok = add_sd_file(name, len);
        }

        file.close();
        usb_keyboard_host_task();
        if (!ok) break;
        // Even at the profile limit, later files may provide the missing
        // socket of a profile already listed. Ignore only new profile names.
    }
    dir.close();

    if (sd_rom_num > 1)
        qsort(sd_roms, (size_t)sd_rom_num, sizeof sd_roms[0], compare_sd_rom);
}

static uint32_t fnv1a_byte(uint32_t h, uint8_t b) {
    return (h ^ b) * 16777619u;
}

static uint32_t fnv1a_u32(uint32_t h, uint32_t value) {
    h = fnv1a_byte(h, (uint8_t)value);
    h = fnv1a_byte(h, (uint8_t)(value >> 8));
    h = fnv1a_byte(h, (uint8_t)(value >> 16));
    h = fnv1a_byte(h, (uint8_t)(value >> 24));
    return h;
}

static int hash_sd_file(const char *path, int expected_len, uint32_t *hash) {
    File file = SD.open(path, FILE_READ);
    if (!file) return 0;

    uint8_t buf[128];
    int remaining = expected_len;
    while (remaining > 0) {
        size_t want = remaining < (int)sizeof buf
                    ? (size_t)remaining
                    : sizeof buf;
        int got = file.read(buf, want);
        if (got <= 0) {
            file.close();
            return 0;
        }
        for (int i = 0; i < got; ++i)
            *hash = fnv1a_byte(*hash, buf[i]);
        remaining -= got;
        usb_keyboard_host_task();
    }

    file.close();
    return 1;
}

static int profile_signature(const sd_rom_entry_t *entry, uint32_t *signature) {
    uint32_t h = 2166136261u;
    h = fnv1a_u32(h, (uint32_t)entry->has_a);
    h = fnv1a_u32(h, (uint32_t)entry->len_a);
    h = fnv1a_u32(h, (uint32_t)entry->has_b);
    h = fnv1a_u32(h, (uint32_t)entry->len_b);

    if (entry->has_a && !hash_sd_file(entry->path_a, entry->len_a, &h)) {
        set_error("EPROM A nelze precist");
        return 0;
    }
    if (entry->has_b && !hash_sd_file(entry->path_b, entry->len_b, &h)) {
        set_error("EPROM B nelze precist");
        return 0;
    }

    *signature = h;
    return 1;
}

static uint32_t sd_payload_size(const sd_rom_entry_t *entry) {
    uint32_t size = 0;
    if (entry->has_a) size += (uint32_t)entry->len_a;
    if (entry->has_b) size += (uint32_t)entry->len_b;
    return size;
}

static int file_reader(void *ctx, uint8_t *dst, size_t len) {
    sd_rom_reader_t *r = (sd_rom_reader_t *)ctx;
    size_t done = 0;
    while (done < len) {
        File *file = NULL;
        uint32_t section_start = 0;
        uint32_t section_len = 0;

        if (r->entry->has_a && r->pos < (uint32_t)r->entry->len_a) {
            file = &r->file_a;
            section_start = 0;
            section_len = (uint32_t)r->entry->len_a;
        } else if (r->entry->has_b) {
            file = &r->file_b;
            section_start = r->entry->has_a ? (uint32_t)r->entry->len_a : 0u;
            section_len = (uint32_t)r->entry->len_b;
        }

        if (!file || !*file || r->pos < section_start ||
            r->pos >= section_start + section_len)
            break;

        size_t want = len - done;
        uint32_t avail = section_start + section_len - r->pos;
        if (want > avail) want = avail;

        int got = file->read(dst + done, want);
        if (got <= 0) break;
        done += (size_t)got;
        r->pos += (uint32_t)got;
        usb_keyboard_host_task();
    }
    return (int)done;
}

static void service_usb(void *) {
    usb_keyboard_host_task();
}

static void init_fallback_profile(void) {
    fallback_profile.name = "Tesla V5 fallback";
    fallback_profile.socket_a = ondra_tesla_v5_a;
    fallback_profile.socket_a_len = ondra_tesla_v5_a_len;
    fallback_profile.socket_b = ondra_tesla_v5_b;
    fallback_profile.socket_b_len = ondra_tesla_v5_b_len;
    fallback_profile.from_sd = 0;
}

static void rebuild_profiles(void) {
    init_fallback_profile();
    profile_num = 0;

    if (sd_rom_num <= 0) {
        profiles[profile_num++] = fallback_profile;
        return;
    }

    for (int i = 0; i < sd_rom_num && profile_num < SD_ROM_MAX; ++i) {
        const sd_rom_entry_t *sd = &sd_roms[i];
        profiles[profile_num].name = sd->name;
        profiles[profile_num].socket_a = sd->has_a ? NULL : ondra_tesla_v5_a;
        profiles[profile_num].socket_a_len = sd->has_a
                                           ? sd->len_a
                                           : ondra_tesla_v5_a_len;
        profiles[profile_num].socket_b = sd->has_b ? NULL : ondra_tesla_v5_b;
        profiles[profile_num].socket_b_len = sd->has_b
                                           ? sd->len_b
                                           : ondra_tesla_v5_b_len;
        profiles[profile_num].from_sd = 1;
        ++profile_num;
    }
}

void ondra_rom_profiles_init(void) {
    scan_sd_roms();
    rebuild_profiles();
}

int ondra_rom_profile_count(void) {
    return profile_num > 0 ? profile_num : 1;
}

int ondra_rom_default_profile(void) {
    return 0;
}

const ondra_rom_profile_t *ondra_rom_profile_get(int index) {
    if (profile_num <= 0) rebuild_profiles();
    if (index < 0) return &fallback_profile;
    if (index < 0 || index >= profile_num) return &profiles[0];
    return &profiles[index];
}

int ondra_rom_profile_prepare(int index) {
    if (profile_num <= 0) rebuild_profiles();
    if (index < 0 || index >= profile_num || !profiles[index].from_sd) {
        last_error[0] = '\0';
        return 1;
    }

    sd_rom_entry_t *entry = &sd_roms[index];
    uint32_t payload_size = sd_payload_size(entry);
    if (!payload_size || payload_size > cart_flash_capacity()) {
        set_error("Nepodporovana velikost profilu ROM");
        return 0;
    }

    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return 0;
    }

    uint32_t signature = 0;
    if (!profile_signature(entry, &signature)) return 0;

    if (!cart_flash_matches(CART_FLASH_SYSTEM_ONDRA, entry->name,
                            payload_size, signature)) {
        sd_rom_reader_t reader = {};
        reader.entry = entry;
        if (entry->has_a) {
            reader.file_a = SD.open(entry->path_a, FILE_READ);
            if (!reader.file_a) {
                set_error("EPROM A nelze otevrit");
                return 0;
            }
        }
        if (entry->has_b) {
            reader.file_b = SD.open(entry->path_b, FILE_READ);
            if (!reader.file_b) {
                if (reader.file_a) reader.file_a.close();
                set_error("EPROM B nelze otevrit");
                return 0;
            }
        }

        vga_suspend();
        int ok = cart_flash_store(CART_FLASH_SYSTEM_ONDRA, entry->name,
                                  payload_size, signature,
                                  file_reader, &reader,
                                  service_usb, NULL);
        vga_resume();
        if (reader.file_a) reader.file_a.close();
        if (reader.file_b) reader.file_b.close();
        if (!ok) {
            set_error(cart_flash_last_error());
            return 0;
        }
    }

    const uint8_t *data = cart_flash_data();
    if (entry->has_a) {
        profiles[index].socket_a = data;
        data += entry->len_a;
    }
    if (entry->has_b)
        profiles[index].socket_b = data;

    last_error[0] = '\0';
    return 1;
}

const char *ondra_rom_profile_last_error(void) { return last_error; }
