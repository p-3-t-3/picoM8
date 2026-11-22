// Menu a média Ondry: výběr EPROM při startu, runtime menu (EPROM, BIN,
// TAPE, barva monitoru). Kreslí se výhradně přes
// sdílené platform/menu.h, takže Ondra vypadá a ovládá se jako ostatní
// stroje. Všechno kromě ondra_boot_selected() běží na Core 1.
#include "ondra.h"
#include "builtin_roms.h"
#include "bin_files.h"
#include "tape_files.h"
#include "ondra_snapshot.h"
#include "../../platform/fb_draw.h"
#include "../../platform/menu.h"
#include "../../platform/sd_pick.h"
#include "../../platform/sd_files.h"
#include "../../platform/settings.h"
#include "../../platform/vga.h"

#include "pico/time.h"
#include <stdio.h>
#include <string.h>

// Potvrzený stav, podle kterého stroj běží.
static volatile int selected_profile;
static char selected_bin_name[32];
static char selected_bin_path[SD_FILE_PATH_MAX];
static char selected_tape_name[32];
static char selected_tape_path[SD_FILE_PATH_MAX];
static char snapshot_rom_name[48];

// Rozpracovaný stav menu; platí až po „Použít změny“.
static int pending_profile;
static int pending_bin_dirty;
static int pending_bin_cleared;
static char pending_bin_name[sizeof selected_bin_name];
static char pending_bin_path[sizeof selected_bin_path];

static void copy_name(char *target, size_t target_size, const char *name) {
    snprintf(target, target_size, "%s", name ? name : "");
}

// ---------------------------------------------------------------------
// Start
// ---------------------------------------------------------------------
static void rom_row(int index, char *line, size_t line_size, void *ctx) {
    (void)ctx;
    const ondra_rom_profile_t *profile = ondra_rom_profile_get(index);
    snprintf(line, line_size, "%s %-17.17s A:%dK B:%dK",
             profile->from_sd ? "SD" : "IN",
             profile->name,
             (profile->socket_a_len + 1023) / 1024,
             (profile->socket_b_len + 1023) / 1024);
}

static int select_rom(int default_index, unsigned flags) {
    ondra_rom_profiles_init();
    return menu_select_list("Výběr dvojice EPROM", "ROM",
                            ondra_rom_profile_count(), default_index,
                            rom_row, NULL, flags);
}

#define ROM_SETTING "ondra.rom"

// The EPROM pair is remembered by name: indices move when SD files change.
static int remembered_rom(void) {
    char name[48];
    if (!picom8_setting_get(ROM_SETTING, name, sizeof name) || !name[0])
        return ondra_rom_default_profile();
    for (int i = 0; i < ondra_rom_profile_count(); ++i)
        if (!strcmp(ondra_rom_profile_get(i)->name, name)) return i;
    return ondra_rom_default_profile();
}

static void remember_rom(int index) {
    if (index >= 0) picom8_setting_set(ROM_SETTING, ondra_rom_profile_get(index)->name);
}

int ondra_menu_prepare(void) {
    menu_set_subtitle("Ondra SPO 186");
    ondra_rom_profiles_init();
    int selected = select_rom(remembered_rom(), MENU_FLAG_CANCEL);
    if (selected < 0) return 0;
    if (!ondra_rom_profile_prepare(selected)) {
        menu_message("EPROM nelze načíst:", ondra_rom_profile_last_error());
        ondra_rom_profile_prepare(-1);
        selected = -1;
    }
    remember_rom(selected);
    selected_profile = selected;
    vga_resync();
    return 1;
}

void ondra_boot_selected(void) {
    ondra_snapshot_set_time(0, 0);
    int index = selected_profile;
    if (index >= ondra_rom_profile_count()) index = 0;
    const ondra_rom_profile_t *profile = ondra_rom_profile_get(index);
    ondra_bus_init(profile->socket_a, profile->socket_a_len,
                   profile->socket_b, profile->socket_b_len);
}

// ---------------------------------------------------------------------
// Kazeta
// ---------------------------------------------------------------------
const char *ondra_tape_state_label(ondra_tape_state_t state) {
    switch (state) {
    case ONDRA_TAPE_ARMED: return "WAIT";
    case ONDRA_TAPE_PLAYING: return "PLAY";
    case ONDRA_TAPE_FINISHED: return "DONE";
    case ONDRA_TAPE_ERROR: return "ERR";
    case ONDRA_TAPE_RECORDING: return "REC";
    case ONDRA_TAPE_STOPPED:
    default: return "STOP";
    }
}

// ---------------------------------------------------------------------
// Runtime menu
// ---------------------------------------------------------------------
enum {
    ITEM_ROM = 0,
    ITEM_BIN,
    ITEM_APPLY,
    ITEM_TAPE,
    ITEM_SNAPSHOT,
    ITEM_SCREEN,
    ITEM_NMI
};

static const char *detail_rom(void) {
    if (pending_profile == -2) return snapshot_rom_name;
    return ondra_rom_profile_get(pending_profile)->name;
}

static const char *detail_bin(void) { return pending_bin_name; }

static const char *detail_tape(void) {
    static char detail[40];
    ondra_tape_state_t state = ondra_tape_file_state();
    const char *label = ondra_tape_state_label(state);

    if (selected_tape_name[0]) {
        if (state == ONDRA_TAPE_PLAYING)
            snprintf(detail, sizeof detail, "%-18.18s %s %3d%%",
                     selected_tape_name, label,
                     ondra_tape_file_progress_percent());
        else
            snprintf(detail, sizeof detail, "%-24.24s %s",
                     selected_tape_name, label);
    } else {
        snprintf(detail, sizeof detail, "%s", label);
    }
    return detail;
}

static const char *detail_apply(void) {
    if (pending_profile != selected_profile) return "s resetem";
    if (pending_bin_dirty || pending_bin_cleared) return "bez resetu";
    return "beze změn";
}

static const char *detail_screen(void) {
    return ondra_monitor_color_name(ondra_monitor_color_get());
}

static const char *detail_snapshot(void) { return "Uložit / načíst stav"; }

static uint8_t swatch_screen(void) {
    switch (ondra_monitor_color_get()) {
    case ONDRA_MONITOR_GREEN: return VGA_RGB4(0, 3, 1);
    case ONDRA_MONITOR_AMBER: return VGA_RGB4(3, 2, 0);
    case ONDRA_MONITOR_WHITE:
    default: return VGA_RGB4(3, 3, 3);
    }
}

static const machine_menu_item_t items[] = {
    [ITEM_ROM]      = { "EPROM", detail_rom, NULL },
    [ITEM_BIN]      = { "BIN", detail_bin, NULL },
    [ITEM_APPLY]    = { "Použít změny", detail_apply, NULL },
    [ITEM_TAPE]     = { "Kazeta", detail_tape, NULL },
    [ITEM_SNAPSHOT] = { "Snapshot", detail_snapshot, NULL },
    [ITEM_SCREEN]   = { "Obraz", detail_screen, swatch_screen },
    [ITEM_NMI]      = { "NMI", NULL, NULL },
};

static void menu_open(void) {
    pending_profile = selected_profile;
    pending_bin_dirty = 0;
    pending_bin_cleared = 0;
    copy_name(pending_bin_name, sizeof pending_bin_name, selected_bin_name);
    copy_name(pending_bin_path, sizeof pending_bin_path, selected_bin_path);
}

static machine_menu_result_t choose_rom(void) {
    int selected = select_rom(pending_profile, MENU_FLAG_CANCEL);
    if (selected >= 0 && selected != pending_profile) {
        pending_profile = selected;
        pending_bin_dirty = 0;
        pending_bin_cleared = 1;
        pending_bin_name[0] = '\0';
        pending_bin_path[0] = '\0';
    }
    return MACHINE_MENU_STAY;
}

static machine_menu_result_t choose_bin(void) {
    const sd_pick_t pick = {
        .title = "Výběr BIN souboru", .unit = "BIN", .dir = "/ondra/bins", .ext = "bin",
        .current = pending_bin_path,
        .error_title = "BIN nelze vybrat:", .empty_title = "Žádný BIN soubor:",
    };
    char path[SD_FILE_PATH_MAX];
    if (sd_pick_file(&pick, path, sizeof path) == SD_PICK_FILE) {
        pending_bin_dirty = 1;
        pending_bin_cleared = 0;
        copy_name(pending_bin_name, sizeof pending_bin_name, sd_base_name(path));
        copy_name(pending_bin_path, sizeof pending_bin_path, path);
    }
    return MACHINE_MENU_STAY;
}

// While a tape runs, the first row stops it.
static machine_menu_result_t choose_tape(void) {
    static const char *const stop[] = { "-- zastavit kazetu" };
    int has_stop = ondra_tape_file_state() != ONDRA_TAPE_STOPPED;
    const sd_pick_t pick = {
        .title = "Výběr TAP kazety", .unit = "TAP", .dir = "/ondra/tapes", .ext = "tap",
        .fixed = stop, .fixed_count = has_stop, .current = selected_tape_path,
        .default_row = has_stop,
        .error_title = "TAP nelze vybrat:", .empty_title = "Žádný TAP soubor:",
    };
    char path[SD_FILE_PATH_MAX];
    int picked = sd_pick_file(&pick, path, sizeof path);
    if (picked == SD_PICK_FIXED(0)) {
        ondra_tape_file_stop();
        return MACHINE_MENU_RESUME;
    }
    if (picked != SD_PICK_FILE) return MACHINE_MENU_STAY;
    if (!ondra_tape_file_play(path)) {
        menu_message("TAP nelze přehrát:", ondra_tape_file_last_error());
        return MACHINE_MENU_STAY;
    }
    copy_name(selected_tape_name, sizeof selected_tape_name, sd_base_name(path));
    copy_name(selected_tape_path, sizeof selected_tape_path, path);
    return MACHINE_MENU_RESUME;
}

static machine_menu_result_t apply_changes(void) {
    int rom_changed = pending_profile != selected_profile;
    if (rom_changed) {
        if (!ondra_rom_profile_prepare(pending_profile)) {
            menu_message("EPROM nelze načíst:",
                         ondra_rom_profile_last_error());
            return MACHINE_MENU_STAY;
        }
        ondra_tape_file_stop();
        selected_profile = pending_profile;
        remember_rom(selected_profile);
        ondra_boot_selected();
    }

    if (pending_bin_cleared) {
        selected_bin_name[0] = '\0';
        selected_bin_path[0] = '\0';
    }

    int load_bin = pending_bin_dirty;
    if (load_bin && pending_bin_path[0]) {
        if (!ondra_bin_file_load(pending_bin_path)) {
            menu_message("BIN nelze načíst:", ondra_bin_file_last_error());
            return MACHINE_MENU_STAY;
        }
        copy_name(selected_bin_name, sizeof selected_bin_name,
                  pending_bin_name);
        copy_name(selected_bin_path, sizeof selected_bin_path,
                  pending_bin_path);
    }

    if (rom_changed || load_bin)
        vga_resync();
    return MACHINE_MENU_RESUME;
}

static machine_menu_result_t snapshot_menu(void) {
    static const char *const save[] = { "Uložit snapshot" };
    char last[SD_FILE_PATH_MAX] = "";       // row to highlight next time
    char path[SD_FILE_PATH_MAX];
    for (;;) {
        // An empty/missing folder still offers Save; saving creates it.
        const sd_pick_t pick = {
            .title = "Snapshot - Ondra", .unit = "Stav", .dir = ONDRA_SNAPSHOT_DIR,
            .ext = "esnap", .fixed = save, .fixed_count = 1, .current = last,
            .error_title = "Snapshot nelze vybrat:",
        };
        int picked = sd_pick_file(&pick, path, sizeof path);
        if (picked == SD_PICK_CANCEL) return MACHINE_MENU_STAY;
        if (picked == SD_PICK_NONE) continue;
        if (picked == SD_PICK_FIXED(0)) {
            menu_notice("Ukládám snapshot:", ONDRA_SNAPSHOT_DIR);
            if (!ondra_snapshot_save_new(path, sizeof path)) {
                menu_message("Snapshot nelze uložit:", ondra_snapshot_error());
            } else {
                copy_name(last, sizeof last, path);
                menu_message("Snapshot uložen:", sd_base_name(path));
            }
            continue; // Refresh the saved-file list, including the new snapshot.
        }
        copy_name(last, sizeof last, path);
        menu_notice("Načítám snapshot:", sd_base_name(path));
        if (!ondra_snapshot_load(path)) {
            menu_message("Snapshot nelze načíst:", ondra_snapshot_error());
            continue;
        }
        snprintf(snapshot_rom_name, sizeof snapshot_rom_name, "ESNAP %.40s", sd_base_name(path));
        selected_profile = pending_profile = -2;
        selected_bin_name[0] = selected_bin_path[0] = 0;
        selected_tape_name[0] = selected_tape_path[0] = 0;
        menu_open();
        return ondra_snapshot_paused() ? MACHINE_MENU_STAY : MACHINE_MENU_RESUME;
    }
}

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_ROM: return choose_rom();
    case ITEM_BIN: return choose_bin();
    case ITEM_TAPE: return choose_tape();
    case ITEM_NMI: return MACHINE_MENU_NMI;
    case ITEM_SCREEN:
        ondra_monitor_color_set((ondra_monitor_color_get() + 1) %
                                ONDRA_MONITOR_COUNT);
        return MACHINE_MENU_STAY;
    case ITEM_APPLY: return apply_changes();
    case ITEM_SNAPSHOT: return snapshot_menu();
    default: return MACHINE_MENU_STAY;
    }
}

const machine_menu_t ondra_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
    .scanlines_before = ITEM_NMI,
};
