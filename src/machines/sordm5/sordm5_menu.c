// SORD M5 boot and runtime menu: monitor/cartridge selection.
// Replacing firmware or a cartridge restores the machine's power-on state.
#include "sordm5.h"
#include "sordm5_storage.h"
#include "../../platform/menu.h"
#include "../../platform/boot_media.h"
#include "../../platform/vga.h"

#include <stdio.h>

enum {
    ITEM_MONITOR = 0,
    ITEM_CART,
    ITEM_APPLY,
    ITEM_VIDEO,
    ITEM_ZOOM,
};

// Obraz TMS9918A leží ve framebufferu na 32,32, border VDP kolem něj.
#define IMAGE_X 32
#define IMAGE_Y 32

static int zoom_full = 1;       // výchozí: na celou obrazovku

static void apply_zoom(void) {
    if (zoom_full)
        vga_set_window(IMAGE_X, IMAGE_Y, VDP_WIDTH, VDP_HEIGHT, VGA_ZOOM_SCALE);
    else
        vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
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
    .setting_key = "sordm5.monitor",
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
    .setting_key = "sordm5.cart",
};

// Runtime choices; they take effect on "Použít změny".
static char pending_monitor[SD_FILE_PATH_MAX];
static char pending_cart[SD_FILE_PATH_MAX];

// Back to the computer list. Stay in menu view and only reset the stored
// game window: leaving the view would show the zoomed window for a moment.
static int cancel_prepare(void) {
    sordm5_release_vdp();
    vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
    return 0;
}

int sordm5_menu_prepare(void) {
    vga_menu_view(1);
    menu_set_subtitle("SORD M5");
    if (!sordm5_alloc_vdp()) {
        menu_message("Málo RAM pro obraz:", "TMS9918A");
        return cancel_prepare();
    }
    apply_zoom();
    sordm5_monitor_load("");
    sordm5_cart_load_builtin();
    if (boot_media_choose(&monitor_media, MENU_FLAG_CANCEL, 1) <= 0 ||
        boot_media_choose(&cart_media, MENU_FLAG_CANCEL, 1) <= 0)
        return cancel_prepare();
    vga_menu_view(0);
    return 1;
}

static int monitor_changed(void) {
    return sd_name_compare(pending_monitor, sordm5_monitor_path()) != 0;
}

static int cart_changed(void) {
    return sd_name_compare(pending_cart, sordm5_cart_path()) != 0;
}

static const char *detail_monitor(void) {
    return monitor_changed() ? (pending_monitor[0] ? sd_base_name(pending_monitor)
                                                   : monitor_media.builtin_label)
                             : sordm5_monitor_name();
}

static const char *detail_cart(void) {
    return cart_changed() ? (pending_cart[0] ? sd_base_name(pending_cart)
                                             : cart_media.builtin_label)
                          : sordm5_cart_name();
}

static const char *detail_apply(void) {
    return monitor_changed() || cart_changed() ? "s resetem" : "beze změn";
}

// 4x fills XGA with the active picture; 3x includes the VDP border.
static const char *detail_zoom(void) {
    return zoom_full ? "4x (celá obrazovka)" : "3x (s okrajem)";
}

// PAL je poctivé video evropského kusu, NTSC zase srovná hodiny BASICu:
// ten počítá snímky a jeho ROM čeká 60 Hz (na PAL jde minuta ~70 s).
static const char *detail_video(void) { return sordm5_fps_name(); }

static const machine_menu_item_t items[] = {
    [ITEM_MONITOR] = { "Monitor", detail_monitor, NULL },
    [ITEM_CART]    = { "Cartridge", detail_cart, NULL },
    [ITEM_APPLY]   = { "Použít změny", detail_apply, NULL },
    [ITEM_VIDEO]   = { "Video", detail_video, NULL },
    [ITEM_ZOOM]    = { "Zvětšení", detail_zoom, NULL },
};

static void menu_open(void) {
    snprintf(pending_monitor, sizeof pending_monitor, "%s", sordm5_monitor_path());
    snprintf(pending_cart, sizeof pending_cart, "%s", sordm5_cart_path());
}

static void pick(const boot_media_t *media, char *pending) {
    char path[SD_FILE_PATH_MAX];
    if (boot_media_pick(media, pending, path, sizeof path) > 0)
        snprintf(pending, SD_FILE_PATH_MAX, "%s", path);
}

// Replacing the monitor or the cartridge restores the power-on state.
static machine_menu_result_t apply_changes(void) {
    if (!monitor_changed() && !cart_changed()) return MACHINE_MENU_RESUME;
    int changed = 0;
    if (monitor_changed()) changed |= boot_media_load(&monitor_media, pending_monitor);
    if (cart_changed()) changed |= boot_media_load(&cart_media, pending_cart);
    menu_open();
    if (!changed) return MACHINE_MENU_STAY;
    sordm5_bus_reset(1);
    return MACHINE_MENU_RESUME;
}

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_MONITOR: pick(&monitor_media, pending_monitor); break;
    case ITEM_CART: pick(&cart_media, pending_cart); break;
    case ITEM_APPLY: return apply_changes();
    case ITEM_VIDEO: sordm5_fps_toggle(); break;
    case ITEM_ZOOM:
        zoom_full = !zoom_full; // projeví se po návratu z menu
        apply_zoom();
        break;
    }
    return MACHINE_MENU_STAY;
}

const machine_menu_t sordm5_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
};
