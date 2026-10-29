// MSX1 boot and runtime menu: BIOS/cartridge selection and video scaling.
// Replacing firmware or a cartridge restores the machine's power-on state.
#include "msx1.h"
#include "msx1_storage.h"
#include "../../platform/menu.h"
#include "../../platform/boot_media.h"
#include "../../platform/cart_flash.h"
#include "../../platform/vga.h"

#include <stdio.h>

enum {
    ITEM_CART = 0,
    ITEM_MAPPER,
    ITEM_BIOS,
    ITEM_ZOOM,
};

// Obraz TMS9918A leží ve framebufferu na 32,32 (border VDP kolem něj).
#define IMAGE_X 32
#define IMAGE_Y 32

static int zoom_full = 1;

static void apply_zoom(void) {
    if (zoom_full)
        vga_set_window(IMAGE_X, IMAGE_Y, VDP_WIDTH, VDP_HEIGHT, VGA_ZOOM_SCALE);
    else
        vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
}

static const boot_media_t bios_media = {
    .title = "Výběr BIOSu", .unit = "BIOS",
    .builtin_label = "vestavěný C-BIOS (bez BASICu)",
    .default_name = MSX1_SD_BIOS_DEFAULT,
    .error_title = "BIOS nelze načíst:",
    .min_size = MSX1_BIOS_SIZE, .max_size = MSX1_BIOS_SIZE,
    .scan = msx1_bios_scan, .count = msx1_bios_count,
    .entry = msx1_bios_entry, .release = msx1_bios_release,
    .active_path = msx1_bios_path, .load = msx1_bios_load,
    .last_error = msx1_bios_last_error,
};

static boot_media_t cart_media(void) {
    boot_media_t media = {
        .title = "Výběr cartridge", .unit = "Cart",
        .builtin_label = msx1_bios_path()[0] ? "bez cartridge (spustit BIOS)" : NULL,
        .error_title = "Cartridge nelze načíst:",
        .empty_message = "C-BIOS vyžaduje cartridge.",
        .min_size = 0x2000u, .max_size = cart_flash_capacity(),
        .scan = msx1_cart_scan, .count = msx1_cart_count,
        .entry = msx1_cart_entry, .release = msx1_cart_release,
        .active_path = msx1_cart_path, .load = msx1_cart_load,
        .last_error = msx1_cart_last_error,
    };
    return media;
}

static int choose_bios(unsigned flags) {
    return boot_media_choose(&bios_media, flags, 0) > 0;
}

static int choose_cart(unsigned flags) {
    boot_media_t media = cart_media();
    return boot_media_choose(&media, flags, 0) > 0;
}

// Firmware first, cartridge second. Core 0 stays stopped until both are ready.
int msx1_menu_prepare(void) {
    vga_menu_view(1);
    menu_set_subtitle("MSX1 (PAL)");
    if (!msx1_alloc_vdp()) {
        menu_message("Málo RAM pro obraz:", "TMS9918A");
        vga_menu_view(0);
        return 0;
    }
    apply_zoom();
    msx1_bios_load("");
    msx1_cart_load("");
    if (boot_media_choose(&bios_media, MENU_FLAG_AUTOBOOT, 1) <= 0) {
        msx1_release_vdp();
        vga_menu_view(0);
        return 0;
    }
    int result;
    unsigned flags = MENU_FLAG_AUTOBOOT | MENU_FLAG_CANCEL;
    do {
        boot_media_t media = cart_media();
        result = boot_media_choose(&media, flags, 1);
        flags = MENU_FLAG_CANCEL; // After an error, wait for an explicit choice.
    } while (result == 0); // A failed cartridge must not boot an empty C-BIOS.
    if (result < 0) msx1_release_vdp();
    vga_menu_view(0);
    return result > 0;
}

static const char *detail_cart(void) { return msx1_cart_detail(); }

// Detekce mapperu je heuristika; když se u konkrétní hry netrefí, dá se
// typ vnutit ručně (jinak jde taky přes jméno souboru, „hra [Konami].rom“).
static const char *detail_mapper(void) {
    return msx1_cart_mapper_label(msx1_cart_get_mapper());
}

static const char *detail_bios(void) { return msx1_bios_detail(); }

static const char *detail_zoom(void) {
    return zoom_full ? "4x (celá obrazovka)" : "3x (s okrajem)";
}

static const machine_menu_item_t items[] = {
    [ITEM_CART]   = { "Cartridge", detail_cart, NULL },
    [ITEM_MAPPER] = { "Mapper", detail_mapper, NULL },
    [ITEM_BIOS]   = { "BIOS", detail_bios, NULL },
    [ITEM_ZOOM]   = { "Zvětšení", detail_zoom, NULL },
};

static machine_menu_result_t menu_select(int index) {
    if (index == ITEM_MAPPER) {
        // 0 = Auto, pak Normal, ASCII8, ASCII16, Konami, KonamiSCC.
        msx1_cart_set_mapper((msx1_cart_get_mapper() + 1) % 6);
        // Znovu nahrát cartridge, ať se nový mapper projeví hned.
        const char *path = msx1_cart_path();
        if (path[0] && msx1_cart_load(path)) {
            msx1_bus_reset(1);
            return MACHINE_MENU_RESUME;
        }
        return MACHINE_MENU_STAY;
    }
    if (index == ITEM_BIOS) {
        if (!choose_bios(MENU_FLAG_CANCEL)) return MACHINE_MENU_STAY;
        // Cartridge sedí v jiné přihrádce flash, takže ji výměna BIOSu
        // nerozpojí — obnoví se stav po zapnutí.
        msx1_bus_reset(1);
        return MACHINE_MENU_RESUME;
    }
    if (index == ITEM_ZOOM) {
        zoom_full = !zoom_full;
        apply_zoom();
        return MACHINE_MENU_STAY;
    }
    if (index != ITEM_CART) return MACHINE_MENU_STAY;
    if (!choose_cart(MENU_FLAG_CANCEL)) return MACHINE_MENU_STAY;
    msx1_bus_reset(1);
    return MACHINE_MENU_RESUME;
}

const machine_menu_t msx1_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = NULL,
    .select = menu_select,
    .cancel = NULL,
};
