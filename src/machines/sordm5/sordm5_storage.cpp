#include "sordm5_storage.h"

#include <SD.h>
#include <stdio.h>
#include <string.h>
#include "sd_files.h"
#include "cart_flash.h"
#include "vga.h"

extern "C" {
#include "sordm5.h"
#include "usb_keyboard_host.h"
}

#define CART_FLASH_SYSTEM_SORD 0x35444F53u   // "SORD"

#define CART_NONE_NAME       "bez cartridge"
#define CART_BUILTIN_NAME    "vestavěný BASIC-F"
#define MONITOR_BUILTIN_NAME "vestavěný"

static char last_error[80];
static char cart_path[SD_FILE_PATH_MAX];
static char monitor_path[SD_FILE_PATH_MAX];
static int cart_builtin;

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Chyba SD");
}

// Stejný postup jako u MSX1: obraz se uloží do XIP přihrádky flash a
// sběrnice ho pak čte přímo odtud, takže v machine_ram nezabere nic.
static int file_reader(void *ctx, uint8_t *dst, size_t len) {
    File *file = (File *)ctx;
    size_t done = 0;
    while (done < len) {
        int got = file->read(dst + done, len - done);
        if (got <= 0) break;
        done += (size_t)got;
        usb_keyboard_host_task();
    }
    return (int)done;
}

static void service_usb(void *ctx) {
    (void)ctx;
    usb_keyboard_host_task();
}

// Otisk hlavičky, aby se flash nepřepisovala, když je tam už ten samý obraz.
static int file_signature(File &file, uint32_t size, uint32_t *signature) {
    uint8_t head[64];
    if (!file.seek(0) || !sd_read_exact(file, head, sizeof head)) return 0;
    uint32_t hash = 2166136261u ^ size;
    for (unsigned i = 0; i < sizeof head; ++i) {
        hash ^= head[i];
        hash *= 16777619u;
    }
    *signature = hash;
    return file.seek(0);
}

// Uloží otevřený soubor do přihrádky a ověří, že tam opravdu je.
// Vrací 1 při úspěchu, jinak 0 a text v last_error.
static int store_and_verify(cart_flash_slot_t slot, File &file,
                            const char *name, uint32_t size,
                            uint32_t signature) {
    if (cart_flash_slot_matches(slot, CART_FLASH_SYSTEM_SORD, name, size,
                                signature))
        return 1;                       // tentýž obraz už ve flash je

    vga_suspend();
    int ok = cart_flash_slot_store(slot, CART_FLASH_SYSTEM_SORD, name, size,
                                   signature, file_reader, &file,
                                   service_usb, NULL);
    vga_resume();
    if (!ok) {
        set_error(cart_flash_last_error());
        return 0;
    }

    if (!file.seek(0)) {
        set_error("Obraz nelze převinout");
        return 0;
    }
    const uint8_t *stored = cart_flash_slot_data(slot);
    uint8_t buf[512];
    for (uint32_t pos = 0; pos < size; ) {
        uint32_t want = size - pos;
        if (want > sizeof buf) want = sizeof buf;
        if (!sd_read_exact(file, buf, want)) {
            set_error("Obraz nelze ověřit");
            return 0;
        }
        if (memcmp(buf, stored + pos, want) != 0) {
            set_error("Flash se neshoduje se souborem");
            return 0;
        }
        pos += want;
        usb_keyboard_host_task();
    }
    return 1;
}

// --- monitor ze SD --------------------------------------------------
int sordm5_monitor_scan(void) {
    if (!sd_file_browser_scan(SORDM5_SD_ROM_DIR, "rom,bin")) {
        set_error(sd_card_last_error());
        return 0;
    }
    return 1;
}

int sordm5_monitor_count(void) { return sd_file_browser_count(); }

const sd_file_entry_t *sordm5_monitor_entry(int index) {
    return sd_file_browser_get(index);
}

void sordm5_monitor_release(void) { sd_file_browser_release(); }

int sordm5_monitor_load(const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        sordm5_mount_monitor(NULL);
        monitor_path[0] = '\0';
        return 1;
    }

    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        set_error("Monitor nelze otevřít");
        return 0;
    }
    if (file.size() != SORDM5_MONITOR_SIZE) {
        file.close();
        set_error("Monitor musí mít přesně 8 kB");
        return 0;
    }

    const uint32_t size = SORDM5_MONITOR_SIZE;
    const char *name = sd_base_name(path);
    uint32_t signature = 0;
    if (!file_signature(file, size, &signature)) {
        file.close();
        set_error("Monitor nelze přečíst");
        return 0;
    }

    // Sběrnice může ukazovat do přihrádky, kterou se chystáme přepsat.
    sordm5_mount_monitor(NULL);
    int ok = store_and_verify(CART_FLASH_SLOT_SYSTEM, file, name, size,
                              signature);
    file.close();
    if (!ok) {
        monitor_path[0] = '\0';        // vestavěný monitor už je nasazený
        return 0;
    }

    sordm5_mount_monitor(cart_flash_slot_data(CART_FLASH_SLOT_SYSTEM));
    sd_copy_name(monitor_path, sizeof monitor_path, path);
    return 1;
}

int sordm5_monitor_load_default(void) {
    char path[SD_FILE_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", SORDM5_SD_ROM_DIR,
             SORDM5_SD_MONITOR_DEFAULT);

    if (!sd_card_init() || !SD.exists(path)) {
        sordm5_monitor_load(NULL);      // bez karty jede vestavěný monitor
        return 1;
    }
    return sordm5_monitor_load(path);
}

const char *sordm5_monitor_path(void) { return monitor_path; }

const char *sordm5_monitor_name(void) {
    return monitor_path[0] ? sd_base_name(monitor_path) : MONITOR_BUILTIN_NAME;
}

// Monitor i cartridge sdílí jeden buffer chyby.
const char *sordm5_monitor_last_error(void) { return last_error; }

// --- cartridge ------------------------------------------------------
int sordm5_cart_scan(void) {
    if (!sd_file_browser_scan(SORDM5_SD_CART_DIR, "rom,bin")) {
        set_error(sd_card_last_error());
        return 0;
    }
    return 1;
}

int sordm5_cart_count(void) { return sd_file_browser_count(); }

const sd_file_entry_t *sordm5_cart_entry(int index) {
    return sd_file_browser_get(index);
}

void sordm5_cart_release(void) { sd_file_browser_release(); }

int sordm5_cart_load(const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        sordm5_mount_cart(NULL, 0);
        cart_path[0] = '\0';
        cart_builtin = 0;
        return 1;
    }

    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        set_error("Cartridge nelze otevřít");
        return 0;
    }
    uint32_t size = file.size();
    if (size == 0 || size > SORDM5_CART_MAX) {
        file.close();
        set_error(size ? "Cartridge je větší než 56K" : "Prázdná cartridge");
        return 0;
    }

    const char *name = sd_base_name(path);
    uint32_t signature = 0;
    if (!file_signature(file, size, &signature)) {
        file.close();
        set_error("Cartridge nelze přečíst");
        return 0;
    }

    // Sběrnice může ukazovat do přihrádky, kterou se chystáme přepsat.
    sordm5_mount_cart(NULL, 0);
    cart_path[0] = '\0';
    cart_builtin = 0;
    int ok = store_and_verify(CART_FLASH_SLOT_CART, file, name, size,
                              signature);
    file.close();
    if (!ok) return 0;                  // zůstane jen monitor

    sordm5_mount_cart(cart_flash_slot_data(CART_FLASH_SLOT_CART), size);
    sd_copy_name(cart_path, sizeof cart_path, path);
    return 1;
}

const char *sordm5_cart_path(void) { return cart_path; }

void sordm5_cart_load_builtin(void) {
    // Vestavěný BASIC-F je const pole ve flash, takže se jen namapuje —
    // nekopíruje se nikam.
    sordm5_mount_builtin_cart();
    cart_path[0] = '\0';
    cart_builtin = 1;
    last_error[0] = '\0';
}

int sordm5_cart_is_builtin(void) { return cart_builtin; }

const char *sordm5_cart_name(void) {
    if (cart_path[0]) return sd_base_name(cart_path);
    return cart_builtin ? CART_BUILTIN_NAME : CART_NONE_NAME;
}

const char *sordm5_cart_last_error(void) { return last_error; }
