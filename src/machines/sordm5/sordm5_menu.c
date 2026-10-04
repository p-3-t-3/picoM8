// SORD M5 boot and runtime menu: monitor/cartridge selection.
// Replacing firmware or a cartridge restores the machine's power-on state.
#include "sordm5.h"
#include "sordm5_storage.h"
#include "../../platform/menu.h"
#include "../../platform/boot_media.h"
#include "../../platform/vga.h"

#include <stdio.h>

enum {
    ITEM_CART = 0,
    ITEM_MONITOR,
    ITEM_VIDEO,
    ITEM_ZOOM,
};

// Obraz TMS9918A leží ve framebufferu na 32,32, border VDP kolem něj.
#define IMAGE_X 32
#define IMAGE_Y 32

static int zoom_3x = 1;         // výchozí: na celou obrazovku

static void apply_zoom(void) {
    if (zoom_3x)
        vga_set_window(IMAGE_X, IMAGE_Y, VDP_WIDTH, VDP_HEIGHT, 3);
    else
        vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, 2);
}

static const boot_media_t monitor_media = {
    .title = "Výběr monitoru", .unit = "Monitor",
    .builtin_label = "vestavěný monitor",
    .default_name = SORDM5_SD_MONITOR_DEFAULT,
    .error_title = "Monitor nelze načíst:",
    .min_size = SORDM5_MONITOR_SIZE, .max_size = SORDM5_MONITOR_SIZE,
    .scan = sordm5_monitor_scan, .count = sordm5_monitor_count,
    .entry = sordm5_monitor_entry, .release = sordm5_monitor_release,
    .active_path = sordm5_monitor_path, .load = sordm5_monitor_load,
    .last_error = sordm5_monitor_last_error,
};

static int load_cart_or_basic(const char *path) {
    if (!path || !path[0]) {
        sordm5_cart_load_builtin();
        return 1;
    }
    return sordm5_cart_load(path);
}

static const boot_media_t cart_media = {
    .title = "Výběr cartridge", .unit = "Cart",
    .builtin_label = "vestavěný BASIC-F",
    .error_title = "Cartridge nelze načíst:",
    .min_size = 1, .max_size = SORDM5_CART_MAX,
    .scan = sordm5_cart_scan, .count = sordm5_cart_count,
    .entry = sordm5_cart_entry, .release = sordm5_cart_release,
    .active_path = sordm5_cart_path, .load = load_cart_or_basic,
    .last_error = sordm5_cart_last_error,
};

static int choose_monitor(unsigned flags) {
    return boot_media_choose(&monitor_media, flags, 0) > 0;
}

static int choose_cart(unsigned flags) {
    return boot_media_choose(&cart_media, flags, 0) > 0;
}

int sordm5_menu_prepare(void) {
    vga_menu_view(1);
    menu_set_subtitle("SORD M5");
    if (!sordm5_alloc_vdp()) {
        menu_message("Málo RAM pro obraz:", "TMS9918A");
        vga_menu_view(0);
        return 0;
    }
    apply_zoom();
    sordm5_monitor_load("");
    sordm5_cart_load_builtin();
    int ready = boot_media_choose(&monitor_media, MENU_FLAG_AUTOBOOT, 1) > 0 &&
                boot_media_choose(&cart_media, MENU_FLAG_AUTOBOOT, 1) > 0;
    vga_menu_view(0);
    return ready;
}

static const char *detail_cart(void) { return sordm5_cart_name(); }

// 3x: 256x192 se zvětší na 768x576, tedy skoro celá obrazovka, ale ořízne
// se border VDP. 2x: celý framebuffer na 640x512 i s borderem.
static const char *detail_zoom(void) {
    return zoom_3x ? "3x (celá obrazovka)" : "2x (s okrajem)";
}

// PAL je poctivé video evropského kusu, NTSC zase srovná hodiny BASICu:
// ten počítá snímky a jeho ROM čeká 60 Hz (na PAL jde minuta ~70 s).
static const char *detail_video(void) { return sordm5_fps_name(); }

static const char *detail_monitor(void) { return sordm5_monitor_name(); }

static const machine_menu_item_t items[] = {
    [ITEM_CART]    = { "Cartridge", detail_cart, NULL },
    [ITEM_MONITOR] = { "Monitor ROM", detail_monitor, NULL },
    [ITEM_VIDEO]   = { "Video", detail_video, NULL },
    [ITEM_ZOOM]    = { "Zvětšení", detail_zoom, NULL },
};

static machine_menu_result_t menu_select(int index) {
    if (index == ITEM_VIDEO) {
        sordm5_fps_toggle();
        return MACHINE_MENU_STAY;
    }
    if (index == ITEM_MONITOR) {
        if (!choose_monitor(MENU_FLAG_CANCEL)) return MACHINE_MENU_STAY;
        sordm5_bus_reset(1);
        return MACHINE_MENU_RESUME;
    }
    if (index == ITEM_ZOOM) {
        zoom_3x = !zoom_3x;      // projeví se po návratu z menu
        apply_zoom();
        return MACHINE_MENU_STAY;
    }
    if (index != ITEM_CART) return MACHINE_MENU_STAY;
    if (!choose_cart(MENU_FLAG_CANCEL)) return MACHINE_MENU_STAY;
    sordm5_bus_reset(1);
    return MACHINE_MENU_RESUME;
}

const machine_menu_t sordm5_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = NULL,
    .select = menu_select,
    .cancel = NULL,
};
