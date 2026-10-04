#include "msx1_storage.h"

#include <SD.h>
#include <stdio.h>
#include <string.h>
#include "sd_files.h"
#include "cart_flash.h"
#include "vga.h"

extern "C" {
#include "msx1.h"
#include "msx1_cartridge.h"
#include "usb_keyboard_host.h"
}

#define CART_FLASH_SYSTEM_MSX1 0x3158534Du   // "MSX1"
#define CART_NONE_NAME "bez cartridge"
#define BIOS_BUILTIN_NAME "vestavěný C-BIOS"

static char last_error[80];
static char cart_path[SD_FILE_PATH_MAX];
static char cart_detail[40];
static char bios_path[SD_FILE_PATH_MAX];
static char bios_detail[40] = "C-BIOS bez BASICu";
static int forced_mapper;               // 0 = Auto

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Chyba SD");
}

int msx1_cart_scan(void) {
    if (!sd_file_browser_scan(MSX1_SD_CART_DIR, "rom,bin,mx1")) {
        set_error(sd_card_last_error());
        return 0;
    }
    return 1;
}

int msx1_cart_count(void) { return sd_file_browser_count(); }

const sd_file_entry_t *msx1_cart_entry(int index) {
    return sd_file_browser_get(index);
}

void msx1_cart_release(void) { sd_file_browser_release(); }

// Čte se po blocích do flash; mezi nimi se obslouží USB, ať klávesnice
// neodpadne při velké MegaROM. cart_flash_store() čeká POČET přečtených
// bajtů, ne příznak úspěchu.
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

// Otisk obrazu, aby se nepřepisovala flash, když je tam už ta samá hra.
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

// --- BIOS ze SD -----------------------------------------------------
int msx1_bios_scan(void) {
    if (!sd_file_browser_scan(MSX1_SD_ROM_DIR, "rom,bin")) {
        set_error(sd_card_last_error());
        return 0;
    }
    return 1;
}

int msx1_bios_count(void) { return sd_file_browser_count(); }

const sd_file_entry_t *msx1_bios_entry(int index) {
    return sd_file_browser_get(index);
}

void msx1_bios_release(void) { sd_file_browser_release(); }

static void bios_use_builtin(void) {
    msx1_bus_set_bios(NULL);
    bios_path[0] = '\0';
    snprintf(bios_detail, sizeof bios_detail, "C-BIOS bez BASICu");
}

int msx1_bios_load(const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        bios_use_builtin();
        return 1;
    }

    if (!sd_card_init()) {
        set_error(sd_card_last_error());
        return 0;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        set_error("BIOS nelze otevřít");
        return 0;
    }
    if (file.size() != MSX1_BIOS_SIZE) {
        file.close();
        set_error("BIOS musí mít přesně 32 kB");
        return 0;
    }

    const uint32_t size = MSX1_BIOS_SIZE;
    const char *name = sd_base_name(path);
    uint32_t signature = 0;
    if (!file_signature(file, size, &signature)) {
        file.close();
        set_error("BIOS nelze přečíst");
        return 0;
    }

    if (!cart_flash_slot_matches(CART_FLASH_SLOT_SYSTEM, CART_FLASH_SYSTEM_MSX1,
                                 name, size, signature)) {
        // Sběrnice zatím ukazuje do flash, kterou se chystáme přepsat.
        msx1_bus_set_bios(NULL);
        vga_suspend();
        int ok = cart_flash_slot_store(CART_FLASH_SLOT_SYSTEM,
                                       CART_FLASH_SYSTEM_MSX1, name, size,
                                       signature, file_reader, &file,
                                       service_usb, NULL);
        vga_resume();
        if (!ok) {
            file.close();
            bios_use_builtin();         // sběrnice už na C-BIOSu je
            set_error(cart_flash_last_error());
            return 0;
        }

        // BIOS se čte přes XIP při každém přístupu do slotu 0, takže tichá
        // odchylka by se hledala hůř než u cartridge. Ověří se celý.
        if (!file.seek(0)) {
            file.close();
            bios_use_builtin();
            set_error("BIOS nelze převinout");
            return 0;
        }
        const uint8_t *stored = cart_flash_slot_data(CART_FLASH_SLOT_SYSTEM);
        uint8_t buf[512];
        for (uint32_t pos = 0; pos < size; ) {
            uint32_t want = size - pos;
            if (want > sizeof buf) want = sizeof buf;
            if (!sd_read_exact(file, buf, want)) {
                file.close();
                bios_use_builtin();
                set_error("BIOS nelze ověřit");
                return 0;
            }
            if (memcmp(buf, stored + pos, want) != 0) {
                file.close();
                bios_use_builtin();
                set_error("Flash se neshoduje se souborem");
                return 0;
            }
            pos += want;
            usb_keyboard_host_task();
        }
    }
    file.close();

    msx1_bus_set_bios(cart_flash_slot_data(CART_FLASH_SLOT_SYSTEM));
    sd_copy_name(bios_path, sizeof bios_path, path);
    sd_copy_name(bios_detail, sizeof bios_detail, sd_base_name(path));
    return 1;
}

int msx1_bios_load_default(void) {
    char path[SD_FILE_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", MSX1_SD_ROM_DIR, MSX1_SD_BIOS_DEFAULT);

    if (!sd_card_init()) {              // bez karty prostě zůstane C-BIOS
        bios_use_builtin();
        return 1;
    }
    if (!SD.exists(path)) {
        bios_use_builtin();
        return 1;
    }
    if (!msx1_bios_load(path)) {
        bios_use_builtin();
        return 0;
    }
    return 1;
}

const char *msx1_bios_path(void) { return bios_path; }

const char *msx1_bios_name(void) {
    return bios_path[0] ? sd_base_name(bios_path) : BIOS_BUILTIN_NAME;
}

const char *msx1_bios_detail(void) { return bios_detail; }

// BIOS i cartridge sdílí jeden buffer chyby; oba názvy ať jsou čitelné
// na místě volání.
const char *msx1_bios_last_error(void) { return last_error; }

// --- cartridge ------------------------------------------------------
int msx1_cart_load(const char *path) {
    last_error[0] = '\0';

    if (!path || !path[0]) {
        msx_cart_unmount();
        cart_path[0] = '\0';
        cart_detail[0] = '\0';
        return 1;
    }

    // Runtime mapper changes can pass cart_path itself. Keep it stable while
    // clearing metadata before a flash rewrite or after a failed load.
    char selected_path[SD_FILE_PATH_MAX];
    if (strlen(path) >= sizeof selected_path) {
        set_error("Cesta k souboru je příliš dlouhá");
        return 0;
    }
    sd_copy_name(selected_path, sizeof selected_path, path);
    path = selected_path;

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
    if (size < 0x2000u || size > cart_flash_capacity()) {
        file.close();
        set_error(size < 0x2000u ? "Cartridge je moc malá"
                                 : "Cartridge se nevejde do flash");
        return 0;
    }

    const char *name = sd_base_name(path);
    uint32_t signature = 0;
    if (!file_signature(file, size, &signature)) {
        file.close();
        set_error("Cartridge nelze přečíst");
        return 0;
    }

    // Tentýž obraz už ve flash být může; přepisuje se jen když je jiný.
    if (!cart_flash_matches(CART_FLASH_SYSTEM_MSX1, name, size, signature)) {
        msx_cart_unmount();             // ukazatel do flash teď neplatí
        cart_path[0] = '\0';
        cart_detail[0] = '\0';
        vga_suspend();
        int ok = cart_flash_store(CART_FLASH_SYSTEM_MSX1, name, size,
                                  signature, file_reader, &file,
                                  service_usb, NULL);
        vga_resume();
        if (!ok) {
            file.close();
            set_error(cart_flash_last_error());
            return 0;
        }

        // Kontrola, že ve flash je opravdu ten soubor: u MegaROM se čte
        // přes XIP každý bajt hry, takže tichá odchylka by se hledala zle.
        if (!file.seek(0)) {
            file.close();
            set_error("Cartridge nelze převinout");
            return 0;
        }
        const uint8_t *stored = cart_flash_data();
        uint8_t buf[512];
        for (uint32_t pos = 0; pos < size; ) {
            uint32_t want = size - pos;
            if (want > sizeof buf) want = sizeof buf;
            if (!sd_read_exact(file, buf, want)) {
                file.close();
                set_error("Cartridge nelze ověřit");
                return 0;
            }
            if (memcmp(buf, stored + pos, want) != 0) {
                file.close();
                set_error("Flash se neshoduje se souborem");
                return 0;
            }
            pos += want;
            usb_keyboard_host_task();
        }
    }
    file.close();

    msx_cart_mapper_t mapper = forced_mapper
                                   ? (msx_cart_mapper_t)forced_mapper
                                   : msx_cart_mapper_hint(name);
    if (!msx_cart_mount(cart_flash_data(), size, mapper)) {
        set_error("Cartridge nelze připojit");
        return 0;
    }

    sd_copy_name(cart_path, sizeof cart_path, path);
    snprintf(cart_detail, sizeof cart_detail, "%s (%s, %luK)",
             sd_base_name(path), msx_cart_mapper_name(msx_cart_mapper()),
             (unsigned long)(size / 1024u));
    return 1;
}

const char *msx1_cart_path(void) { return cart_path; }

const char *msx1_cart_name(void) {
    return cart_path[0] ? sd_base_name(cart_path) : CART_NONE_NAME;
}

const char *msx1_cart_detail(void) {
    return cart_path[0] ? cart_detail : CART_NONE_NAME;
}

const char *msx1_cart_last_error(void) { return last_error; }

void msx1_cart_set_mapper(int mapper) {
    if (mapper >= 0 && mapper <= MSX_CART_KONAMI_SCC) forced_mapper = mapper;
}

int msx1_cart_get_mapper(void) { return forced_mapper; }

const char *msx1_cart_mapper_label(int mapper) {
    return mapper ? msx_cart_mapper_name((msx_cart_mapper_t)mapper)
                  : "Auto (detekce)";
}
