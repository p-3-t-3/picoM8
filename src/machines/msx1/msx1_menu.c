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
    ITEM_BIOS = 0,
    ITEM_CART,
    ITEM_MAPPER,
    ITEM_APPLY,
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
    .setting_key = "msx1.bios",
};

// Only an SD BIOS can start without a cartridge; C-BIOS needs one.
static boot_media_t cart_media(const char *bios_path) {
    boot_media_t media = {
        .title = "Výběr cartridge", .unit = "Cart",
        .builtin_label = bios_path[0] ? "bez cartridge (spustit BIOS)" : NULL,
        .error_title = "Cartridge nelze načíst:",
        .empty_message = "C-BIOS vyžaduje cartridge.",
        .min_size = 0x2000u, .max_size = cart_flash_capacity(),
        .scan = msx1_cart_scan, .count = msx1_cart_count,
        .entry = msx1_cart_entry, .release = msx1_cart_release,
        .active_path = msx1_cart_path, .load = msx1_cart_load,
        .last_error = msx1_cart_last_error,
        .setting_key = "msx1.cart",
    };
    return media;
}

// Runtime choices; they take effect on "Použít změny".
static char pending_bios[SD_FILE_PATH_MAX];
static char pending_cart[SD_FILE_PATH_MAX];
static int pending_mapper;

// Back to the computer list. Stay in menu view and only reset the stored
// game window: leaving the view would show the zoomed window for a moment.
static int cancel_prepare(void) {
    msx1_release_vdp();
    vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
    return 0;
}

// Firmware first, cartridge second. Core 0 stays stopped until both are ready.
int msx1_menu_prepare(void) {
    vga_menu_view(1);
    menu_set_subtitle("MSX1 (PAL)");
    if (!msx1_alloc_vdp()) {
        menu_message("Málo RAM pro obraz:", "TMS9918A");
        return cancel_prepare();
    }
    apply_zoom();
    msx1_bios_load("");
    msx1_cart_load("");
    if (boot_media_choose(&bios_media, MENU_FLAG_CANCEL, 1) <= 0)
        return cancel_prepare();
    int result;
    do {
        boot_media_t media = cart_media(msx1_bios_path());
        result = boot_media_choose(&media, MENU_FLAG_CANCEL, 1);
    } while (result == 0); // A failed cartridge must not boot an empty C-BIOS.
    if (result < 0) return cancel_prepare();
    vga_menu_view(0);
    return 1;
}

static int bios_changed(void) {
    return sd_name_compare(pending_bios, msx1_bios_path()) != 0;
}

static int cart_changed(void) {
    return sd_name_compare(pending_cart, msx1_cart_path()) != 0 ||
           pending_mapper != msx1_cart_get_mapper();
}

static const char *detail_bios(void) {
    if (!bios_changed()) return msx1_bios_detail();
    return pending_bios[0] ? sd_base_name(pending_bios) : bios_media.builtin_label;
}

static const char *detail_cart(void) {
    if (sd_name_compare(pending_cart, msx1_cart_path()) == 0) return msx1_cart_detail();
    return pending_cart[0] ? sd_base_name(pending_cart) : "bez cartridge";
}

// Detekce mapperu je heuristika; když se u konkrétní hry netrefí, dá se
// typ vnutit ručně (jinak jde taky přes jméno souboru, „hra [Konami].rom“).
static const char *detail_mapper(void) {
    return msx1_cart_mapper_label(pending_mapper);
}

static const char *detail_apply(void) {
    return bios_changed() || cart_changed() ? "s resetem" : "beze změn";
}

static const char *detail_zoom(void) {
    return zoom_full ? "4x (celá obrazovka)" : "3x (s okrajem)";
}

static const machine_menu_item_t items[] = {
    [ITEM_BIOS]   = { "BIOS", detail_bios, NULL },
    [ITEM_CART]   = { "Cartridge", detail_cart, NULL },
    [ITEM_MAPPER] = { "Mapper", detail_mapper, NULL },
    [ITEM_APPLY]  = { "Použít změny", detail_apply, NULL },
    [ITEM_ZOOM]   = { "Zvětšení", detail_zoom, NULL },
};

static void menu_open(void) {
    snprintf(pending_bios, sizeof pending_bios, "%s", msx1_bios_path());
    snprintf(pending_cart, sizeof pending_cart, "%s", msx1_cart_path());
    pending_mapper = msx1_cart_get_mapper();
}

static void pick_bios(void) {
    char path[SD_FILE_PATH_MAX];
    if (boot_media_pick(&bios_media, pending_bios, path, sizeof path) > 0)
        snprintf(pending_bios, sizeof pending_bios, "%s", path);
}

static void pick_cart(void) {
    char path[SD_FILE_PATH_MAX];
    boot_media_t media = cart_media(pending_bios);
    if (boot_media_pick(&media, pending_cart, path, sizeof path) > 0)
        snprintf(pending_cart, sizeof pending_cart, "%s", path);
}

// Cartridge sedí v jiné přihrádce flash než BIOS, takže je jde měnit
// nezávisle; každá výměna obnoví stav po zapnutí.
static machine_menu_result_t apply_changes(void) {
    if (!bios_changed() && !cart_changed()) return MACHINE_MENU_RESUME;
    if (!pending_bios[0] && !pending_cart[0]) {
        menu_message("C-BIOS vyžaduje cartridge.", "Vyberte cartridge nebo BIOS ze SD.");
        return MACHINE_MENU_STAY;
    }
    int changed = 0;
    if (bios_changed()) changed |= boot_media_load(&bios_media, pending_bios);
    if (cart_changed()) {
        msx1_cart_set_mapper(pending_mapper);
        boot_media_t media = cart_media(msx1_bios_path());
        changed |= boot_media_load(&media, pending_cart);
    }
    menu_open();
    if (!changed) return MACHINE_MENU_STAY;
    msx1_bus_reset(1);
    return MACHINE_MENU_RESUME;
}

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_BIOS: pick_bios(); break;
    case ITEM_CART: pick_cart(); break;
    case ITEM_MAPPER:
        // 0 = Auto, pak Normal, ASCII8, ASCII16, Konami, KonamiSCC.
        pending_mapper = (pending_mapper + 1) % 6;
        break;
    case ITEM_APPLY: return apply_changes();
    case ITEM_ZOOM:
        zoom_full = !zoom_full;
        apply_zoom();
        break;
    }
    return MACHINE_MENU_STAY;
}

const machine_menu_t msx1_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
};
