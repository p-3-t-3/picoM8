// Start a runtime menu PMD 85 (Core 1): výběr monitoru, ROM modulu
// a kazety ze SD. Monitor a modul se jako u Ondry sbírají a platí až po
// „Použít změny“; kazeta se jako u Ondry vloží hned. Restart picoM8
// dodává sdílené menu, takže tu není.
#include "pmd85.h"
#include "pmd85_storage.h"
#include "pmd85_tape.h"
#include "../../platform/menu.h"
#include "../../platform/sd_pick.h"
#include "../../platform/settings.h"

#include <stdio.h>
#include <stdlib.h>

static void model_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    const pmd85_variant_t *variant = pmd85_variant_get((pmd85_variant_id_t)index);
    snprintf(line, size, "%s", variant->name);
}

static int choose_model(pmd85_variant_id_t selected) {
    return menu_select_list("PMD 85 model", "Model", PMD85_MODEL_COUNT,
                            (int)selected, model_row, NULL, MENU_FLAG_CANCEL);
}

#define MODEL_SETTING "pmd85.model"

static void remember_model(void) {
    char value[8];
    snprintf(value, sizeof value, "%d", (int)pmd85_current_variant()->id);
    picom8_setting_set(MODEL_SETTING, value);
}

int pmd85_menu_prepare(void) {
    int selected = (int)pmd85_current_variant()->id;
    if (selected >= PMD85_MODEL_COUNT) selected = PMD85_VARIANT_1;
    char saved[8];
    if (picom8_setting_get(MODEL_SETTING, saved, sizeof saved) && saved[0]) {
        int model = atoi(saved);
        if (model >= 0 && model < PMD85_MODEL_COUNT) selected = model;
    }
    for (;;) {
        selected = choose_model((pmd85_variant_id_t)selected);
        if (selected < 0) return 0;
        pmd85_variant_id_t previous = pmd85_current_variant()->id;
        pmd85_select_variant((pmd85_variant_id_t)selected);
        if (!pmd85_storage_load_boot_assets()) {
            pmd85_select_variant(previous);
            menu_message("Médium PMD 85 nelze načíst:", pmd85_storage_last_error());
            continue;
        }
        if (pmd85_storage_last_error()[0])
            menu_message("ROM modul nelze načíst:", pmd85_storage_last_error());
        remember_model();
        return 1;
    }
}

// Mato: its own ROM from /mato/roms, or the built-in BASIC-G ROM.
int mato_menu_prepare(void) {
    pmd85_select_variant(PMD85_VARIANT_MATO);
    if (!pmd85_storage_load_boot_assets()) {
        menu_message("ROM Maťa nelze načíst:", pmd85_storage_last_error());
        return 0;
    }
    return 1;
}

enum {
    ITEM_MODEL = 0,
    ITEM_MONITOR,
    ITEM_MODULE,
    ITEM_APPLY,
    ITEM_TAPE,
    ITEM_SCREEN
};

// Rozpracovaný stav monitoru a modulu; prázdná cesta = vestavěný monitor
// / bez modulu. Kazeta rozpracovaný stav nemá.
static char pending_path[PMD85_MEDIA_TAPE][SD_FILE_PATH_MAX];
static pmd85_variant_id_t pending_model;

static void copy_text(char *dst, size_t dst_size, const char *src) {
    snprintf(dst, dst_size, "%s", src ? src : "");
}

static int pending_changed(pmd85_media_t media) {
    return sd_name_compare(pending_path[media],
                           pmd85_storage_path(media)) != 0;
}

// ---------------------------------------------------------------------
// Výběr souboru
// ---------------------------------------------------------------------
// File list with an optional first row without a file. Returns 0 after Esc
// or an unusable file, otherwise 1 and the path ("" = the first row).
static int pick_media(pmd85_media_t media, const char *title,
                      const char *unit, const char *first,
                      const char *current, char *path, size_t path_size) {
    const sd_pick_t pick = {
        .title = title, .unit = unit,
        .dir = pmd85_storage_dir(media), .ext = pmd85_storage_ext(media),
        .fixed = &first, .fixed_count = first ? 1 : 0, .current = current,
    };
    int picked = sd_pick_file(&pick, path, path_size);
    return picked == SD_PICK_FILE || picked == SD_PICK_FIXED(0);
}

static void choose_media(pmd85_media_t media, const char *title,
                         const char *unit, const char *first) {
    char path[SD_FILE_PATH_MAX];
    if (pick_media(media, title, unit, first, pending_path[media],
                   path, sizeof path))
        copy_text(pending_path[media], SD_FILE_PATH_MAX, path);
}

static machine_menu_result_t choose_tape(void) {
    char path[SD_FILE_PATH_MAX];
    const char *first = pmd85_tape_inserted() ? "-- vyjmout kazetu" : NULL;
    if (!pick_media(PMD85_MEDIA_TAPE, "Výběr kazety", "Páska", first,
                    pmd85_storage_path(PMD85_MEDIA_TAPE), path, sizeof path))
        return MACHINE_MENU_STAY;

    if (!pmd85_storage_load(PMD85_MEDIA_TAPE, path)) {
        menu_message("Kazetu nelze vložit:", pmd85_storage_last_error());
        return MACHINE_MENU_STAY;
    }
    return MACHINE_MENU_RESUME;
}

// ---------------------------------------------------------------------
// Runtime menu
// ---------------------------------------------------------------------
static const char *detail_pending(pmd85_media_t media, const char *empty) {
    return pending_path[media][0] ? sd_base_name(pending_path[media]) : empty;
}

static const char *detail_monitor(void) {
    return detail_pending(PMD85_MEDIA_MONITOR,
                          pmd85_has_builtin_monitor(pending_model)
                          ? pmd85_builtin_monitor_name(pending_model) : "chybí ROM");
}

static const char *detail_model(void) { return pmd85_variant_get(pending_model)->name; }

static const char *detail_module(void) {
    return detail_pending(PMD85_MEDIA_MODULE, "žádný");
}

static const char *detail_tape(void) {
    static char detail[30];
    if (!pmd85_tape_inserted()) return pmd85_storage_name(PMD85_MEDIA_TAPE);
    snprintf(detail, sizeof detail, "%-23.23s %3d%%",
             pmd85_storage_name(PMD85_MEDIA_TAPE),
             pmd85_tape_progress_percent());
    return detail;
}

// „Monitor“ je u PMD 85 ROM monitoru, obrazovka je proto „Obraz“.
static const char *detail_screen(void) {
    return pmd85_video_mode_name(pmd85_video_mode_get());
}

static uint8_t swatch_screen(void) {
    return pmd85_video_mode_swatch(pmd85_video_mode_get());
}

static const char *detail_apply(void) {
    if (pending_model != pmd85_current_variant()->id) return "s resetem";
    if (pending_changed(PMD85_MEDIA_MONITOR)) return "s resetem";
    if (pending_changed(PMD85_MEDIA_MODULE)) return "bez resetu";
    return "beze změn";
}

static const machine_menu_item_t items[] = {
    [ITEM_MODEL]   = { "Model", detail_model, NULL },
    [ITEM_MONITOR] = { "Monitor", detail_monitor, NULL },
    [ITEM_MODULE]  = { "ROM modul", detail_module, NULL },
    [ITEM_APPLY]   = { "Použít změny", detail_apply, NULL },
    [ITEM_TAPE]    = { "Kazeta", detail_tape, NULL },
    [ITEM_SCREEN]  = { "Obraz", detail_screen, swatch_screen },
};

static void menu_open(void) {
    pending_model = pmd85_current_variant()->id;
    for (int m = 0; m < PMD85_MEDIA_TAPE; ++m)
        copy_text(pending_path[m], SD_FILE_PATH_MAX,
                  pmd85_storage_path((pmd85_media_t)m));
}

// Monitor je od resetu vidět na adrese 0, proto jeho výměna znamená
// obnovení stavu po zapnutí. Modul se čte přes port až na povel monitoru, takže se
// dá vyměnit za běhu.
static machine_menu_result_t apply_changes(void) {
    int model_changed = pending_model != pmd85_current_variant()->id;
    int monitor_changed = pending_changed(PMD85_MEDIA_MONITOR);
    int module_changed = pending_changed(PMD85_MEDIA_MODULE);
    int reset_needed = model_changed;

    if (model_changed) {
        if (!pmd85_storage_load_model(pending_model)) {
            menu_message("Médium PMD 85 nelze načíst:", pmd85_storage_last_error());
            return MACHINE_MENU_STAY;
        }
        if (pmd85_storage_last_error()[0])
            menu_message("ROM modul nelze načíst:", pmd85_storage_last_error());
        remember_model();
        const pmd85_variant_t *variant = pmd85_current_variant();
        char path[SD_FILE_PATH_MAX];
        sd_join_path(path, sizeof path, PMD85_SD_ROM_DIR, variant->monitor_file);
        monitor_changed = sd_name_compare(path, pending_path[PMD85_MEDIA_MONITOR]) != 0 &&
                          pending_changed(PMD85_MEDIA_MONITOR);
        sd_join_path(path, sizeof path, PMD85_SD_MODULE_DIR, variant->module_file);
        module_changed = sd_name_compare(path, pending_path[PMD85_MEDIA_MODULE]) != 0 &&
                         pending_changed(PMD85_MEDIA_MODULE);
    }

    if (monitor_changed) {
        if (!pmd85_storage_load(PMD85_MEDIA_MONITOR,
                                pending_path[PMD85_MEDIA_MONITOR])) {
            menu_message("Monitor nelze načíst:", pmd85_storage_last_error());
            menu_open();
            return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_STAY;
        }
        reset_needed = 1;
    }
    if (module_changed) {
        if (!pmd85_storage_load(PMD85_MEDIA_MODULE,
                                pending_path[PMD85_MEDIA_MODULE])) {
            menu_message("ROM modul nelze načíst:",
                         pmd85_storage_last_error());
            menu_open();
            return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_STAY;
        }
    }

    // The common menu hands RESET back to the CPU core, including model changes.
    return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_RESUME;
}

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_MODEL: {
        int selected = choose_model(pending_model);
        if (selected >= 0 && selected != (int)pending_model) {
            pending_model = (pmd85_variant_id_t)selected;
            const pmd85_variant_t *variant = pmd85_variant_get(pending_model);
            sd_join_path(pending_path[PMD85_MEDIA_MONITOR], SD_FILE_PATH_MAX,
                          PMD85_SD_ROM_DIR, variant->monitor_file);
            sd_join_path(pending_path[PMD85_MEDIA_MODULE], SD_FILE_PATH_MAX,
                          PMD85_SD_MODULE_DIR, variant->module_file);
        }
        return MACHINE_MENU_STAY;
    }
    case ITEM_MONITOR: {
        char builtin[32];
        snprintf(builtin, sizeof builtin, "IN %s", pmd85_builtin_monitor_name(pending_model));
        choose_media(PMD85_MEDIA_MONITOR,
                     pending_model == PMD85_VARIANT_MATO ? "Výběr ROM" : "Výběr monitoru",
                     "ROM", pmd85_has_builtin_monitor(pending_model) ? builtin : NULL);
        return MACHINE_MENU_STAY;
    }
    case ITEM_MODULE:
        choose_media(PMD85_MEDIA_MODULE, "Výběr ROM modulu", "Modul",
                     "-- bez modulu");
        return MACHINE_MENU_STAY;
    case ITEM_TAPE:
        return choose_tape();
    case ITEM_SCREEN:
        pmd85_video_mode_set(pmd85_video_mode_next(pmd85_video_mode_get()));
        return MACHINE_MENU_STAY;
    case ITEM_APPLY:
        return apply_changes();
    default:
        return MACHINE_MENU_STAY;
    }
}

const machine_menu_t pmd85_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
};

// Mato: the PMD 85 menu without the model choice; its "monitor" is the
// whole 16 KB ROM.
static const machine_menu_item_t mato_items[] = {
    { "ROM", detail_monitor, NULL },
    { "ROM modul", detail_module, NULL },
    { "Použít změny", detail_apply, NULL },
    { "Kazeta", detail_tape, NULL },
    { "Obraz", detail_screen, swatch_screen },
};

static machine_menu_result_t mato_menu_select(int index) {
    static const int item[] = {
        ITEM_MONITOR, ITEM_MODULE, ITEM_APPLY, ITEM_TAPE, ITEM_SCREEN
    };
    return index >= 0 && index < (int)(sizeof item / sizeof item[0])
         ? menu_select(item[index]) : MACHINE_MENU_STAY;
}

const machine_menu_t mato_menu = {
    .items = mato_items,
    .count = (int)(sizeof mato_items / sizeof mato_items[0]),
    .open = menu_open,
    .select = mato_menu_select,
    .cancel = NULL,
};
